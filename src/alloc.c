#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <assert.h>
#include <string.h>
#include <arpa/inet.h>
#include <pthread.h>

#include <nlopt.h>

#include "dtrack.h"
#include "timespec.h"
#include "featcalc.h"
#include "nn4.h"
#include "opts.h"
#include "log.h"
#include "map.h"
#include "cyc.h"

#define DO_NOT_UPDATE_RATES 0
#define UPDATE_RATES 1

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct alloc {
	double min_rate;
	double max_rate;
	struct featcalc *fc;
	struct nn4 *nn4;
	struct cyclic *dumpfd;
	time_t last_dump;
	unsigned dump_period;

	/* Threading */
	pthread_t alloc_thread;
	pthread_mutex_t alloc_mutex;
	pthread_cond_t alloc_cond;
	uint8_t update_rates;

	/* temporary storage during optimization: */
	double *pred;
};

static double * alloc_optimize(struct alloc *a, int num_dsts);
static void alloc_min_max_rates(struct alloc *a, const struct opts *opts);

static double opt_expected_missed_changes(unsigned n, const double *x,
		double *grad, void *valloc);
static double opt_probing_budget_constraint(unsigned n, const double *x,
		double *grad, void *valloc);

static void alloc_dump_rates(struct alloc *alloc, struct timespec tstamp,
		int ndsts, const uint32_t *dsts, const double *rates);

static void * alloc_thread(void * vtrack);

/* this function allocates arrays *dsts and *rates for the caller, which
 * should be freed by the caller. */
void alloc_update_rates(struct alloc *a, struct timespec tstamp,
		struct pavl_map *dst2path, uint32_t **dsts, double **rates,
		struct dtrack *dt);

void alloc_submit_update_request(struct alloc *a);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct alloc * alloc_create(const struct opts *opts, /* {{{ */
		struct timespec tstamp, struct dtrack *dt)
{
	struct alloc *alloc = malloc(sizeof(struct alloc));
	if(!alloc) logea(__FILE__, __LINE__, NULL);

	alloc_min_max_rates(alloc, opts);
	alloc->fc = featcalc_create(opts, tstamp);
	if(!alloc->fc) goto out;
	alloc->nn4 = nn4_create(opts);
	if(!alloc->nn4) goto out_featcalc;
	alloc->pred = NULL;

	alloc->dumpfd = NULL;
	alloc->last_dump = 0;
	alloc->dump_period = 0;
	if(opts->output_dir && opts->output_rates_period) {
		char *pfx = malloc(strlen(opts->output_dir) + 10);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/rates", opts->output_dir);
		alloc->dumpfd = cyc_init_periodic(pfx,
				opts->output_rates_period);
		alloc->dump_period = opts->output_rates_period;
		free(pfx);
	}

	// Threading
	alloc->update_rates = DO_NOT_UPDATE_RATES;
	pthread_mutex_init(&alloc->alloc_mutex, NULL);
	pthread_cond_init(&alloc->alloc_cond, NULL);
	if(pthread_create(&alloc->alloc_thread, NULL, alloc_thread, dt)) goto out;

	return alloc;

	out_featcalc:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	featcalc_destroy(alloc->fc);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(alloc);
	return NULL;
} /* }}} */

void alloc_destroy(struct alloc *a) /* {{{ */
{
	void *r;
	alloc_submit_update_request(a);
	int i = pthread_join(a->alloc_thread, &r);
	if(i || r != 0) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(pthread_mutex_destroy(&a->alloc_mutex)) {
		loge(LOG_DEBUG, __FILE__, __LINE__);
	}
	pthread_cond_destroy(&a->alloc_cond);

	if(a->dumpfd) cyc_destroy(a->dumpfd);
	nn4_destroy(a->nn4);
	featcalc_destroy(a->fc);
	assert(a->pred == NULL);
	free(a);
} /* }}} */

static void * alloc_thread(void * vtrack) /* {{{ */
{
	struct dtrack *dt = (struct dtrack*) vtrack;
	struct alloc *alloc = dt->alloc;
	
	while(!(dt->flags & DTRACK_FLAG_STOP)){
		logd(LOG_INFO, "%s: alloc locking\n",	__func__);
		pthread_mutex_lock(&alloc->alloc_mutex);
		alloc->update_rates = DO_NOT_UPDATE_RATES;
		while(!alloc->update_rates){
			pthread_cond_wait(&alloc->alloc_cond, &alloc->alloc_mutex);
		}
		logd(LOG_INFO, "%s: alloc signal\n",	__func__);
		pthread_mutex_unlock(&alloc->alloc_mutex);

		if(dt->flags & DTRACK_FLAG_STOP) pthread_exit(0);

		uint32_t *dsts = NULL;
		double *rates = NULL;
		
		pthread_mutex_lock(&dt->mutex);
		alloc_update_rates(alloc, dt->tstamp, dt->dst2path,
				&dsts, &rates, dt);
		
		seq_update(dt->seq, dsts, rates, dt->dstcnt);
		dt->realloc_tstamp = dt->tstamp;
		dt->initial_rates_updated = 1;
		pthread_mutex_unlock(&dt->mutex);
		
		if(dt->flags & DTRACK_FLAG_STOP) pthread_exit(0);

		logd(LOG_INFO, "%s: alloc updated\n",	__func__);
		free(dsts);
		free(rates);
	}
	pthread_exit(0);
}

void alloc_submit_update_request(struct alloc *a){
	pthread_mutex_lock(&a->alloc_mutex);
	a->update_rates = UPDATE_RATES;
	pthread_cond_signal(&a->alloc_cond);
	pthread_mutex_unlock(&a->alloc_mutex);
}

void alloc_update_rates(struct alloc *a, struct timespec tstamp, /* {{{ */
		struct pavl_map *dst2path, uint32_t **dsts, double **rates,
		struct dtrack *dt)
{

	/* Alloc update needs dt->mutex to be locked because it uses path information
		that can be updated by dtrack_trace_cb */

	logd(LOG_DEBUG, "entering %s: reallocating probing rates\n", __func__);
	*dsts = malloc(map_count(dst2path)*sizeof(uint32_t));
	if(!*dsts) logea(__FILE__, __LINE__, NULL);

	assert(a->pred == NULL);
	a->pred = malloc(map_count(dst2path)*sizeof(double));
	if(!a->pred) logea(__FILE__, __LINE__, NULL);

	struct pavl_map_trav trav;
	struct path *p;
	int i;
	for(p = map_t_first(&trav, dst2path, NULL), i = 0; p;
			p = map_t_next(&trav, NULL), i++) {
		char addr[INET_ADDRSTRLEN];
		double age, prev;
		int nc, ni;
		featcalc_features(a->fc, tstamp, p, &age, &prev, &nc, &ni);
		(*dsts)[i] = path_dst(p);
		a->pred[i] = nn4_predict(a->nn4, age, prev, nc, ni);
		inet_ntop(AF_INET, (*dsts)+i, addr, INET_ADDRSTRLEN);
		logd(LOG_EXTRA, "%d %d %s %g %g %d %d %g\n", i,
				map_count(dst2path), addr, age, prev, nc, ni,
				a->pred[i]);
	}

	/* We release the dtrack's mutex while nlopt is running. */
	int num_dsts = map_count(dst2path);
	pthread_mutex_unlock(&dt->mutex);
	*rates = alloc_optimize(a, num_dsts);
	pthread_mutex_lock(&dt->mutex);

	if(!*rates) goto out;

	free(a->pred);
	a->pred = NULL;

	double sum = 0;
	for(int i = 0; i < map_count(dst2path); i++) sum += (*rates)[i];
	for(int i = 0; i < map_count(dst2path); i++) (*rates)[i] /= sum;
	if(fabs(1 - sum) > 1e-6) {
		logd(LOG_INFO, "%s:%d: probing rates sum less than 1.0\n",
				__FILE__, __LINE__);
	}

	alloc_dump_rates(a, tstamp, map_count(dst2path), *dsts, *rates);

	return;

	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(*dsts);
	*dsts = NULL;
	*rates = NULL;
	free(a->pred);
	a->pred = NULL;
} /* }}} */

void alloc_update_path(struct alloc *a, struct timespec tstamp, /* {{{ */
		const struct path *p)
{
	featcalc_update(a->fc, tstamp, p);
} /* }}} */


/*****************************************************************************
 * static implementations
 ****************************************************************************/
static double * alloc_optimize(struct alloc *a, /* {{{ */
		int num_dsts)
{
	double *rates = malloc(num_dsts*sizeof(double));
	if(!rates) logea(__FILE__, __LINE__, NULL);

	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	logd(LOG_INFO, "nlopt starting\n");
	timespec_logl(LOG_INFO, now);

	nlopt_opt nlo = nlopt_create(NLOPT_LD_MMA, num_dsts);
	if(!nlo) goto out;

	if(nlopt_set_lower_bounds1(nlo, a->min_rate) < 0) goto out_nlo;
	if(nlopt_set_upper_bounds1(nlo, a->max_rate) < 0) goto out_nlo;
	if(nlopt_set_xtol_abs1(nlo, 1e-3/num_dsts) < 0) goto out_nlo;
	if(nlopt_set_maxtime(nlo, 60) < 0) goto out_nlo;
	if(nlopt_set_min_objective(nlo, opt_expected_missed_changes, a) < 0) {
		goto out_nlo;
	}
	if(nlopt_add_inequality_constraint(nlo, opt_probing_budget_constraint,
			a, 1e-9) < 0) {
		goto out_nlo;
	}

	double F;
	for(int i = 0; i < num_dsts; i++) rates[i] = a->min_rate;
	int r = nlopt_optimize(nlo, rates, &F);

	nlopt_destroy(nlo);

	logd(LOG_INFO, "nlopt done. exit code %d, objective %.6f.\n", r, F);
	clock_gettime(CLOCK_REALTIME, &now);
	timespec_logl(LOG_INFO, now);

	return rates;

	out_nlo:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	logd(LOG_DEBUG, "%s:%d: error configuring nlo.\n", __FILE__, __LINE__);
	nlopt_destroy(nlo);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	logd(LOG_DEBUG, "%s:%d: error on nlopt_create.\n", __FILE__, __LINE__);
	free(rates);
	return NULL;
} /* }}} */

static void alloc_min_max_rates(struct alloc *alloc, /* {{{ */
		const struct opts *opts)
{
	alloc->min_rate = 1.0/opts->probing_budget/opts->max_probe_period;
	alloc->max_rate = 1.0/opts->probing_budget/opts->min_probe_period;
	if(alloc->min_rate > 1.0/opts->dstcnt) {
		alloc->min_rate = 1.0/opts->dstcnt;
	}
	if(alloc->max_rate < 1.0/opts->dstcnt) {
		alloc->max_rate = 1.0/opts->dstcnt;
	}
	logd(LOG_INFO, "%s: %.9lf < probing rate < %.9lf\n", __func__,
			alloc->min_rate, alloc->max_rate);
	logd(LOG_INFO, "%s: %d destinations\n", __func__, (int)(opts->dstcnt));
} /* }}} */

static double opt_expected_missed_changes(unsigned n, const double *x, /* {{{ */
		double *grad, void *valloc)
{
	struct alloc *a = (struct alloc *)valloc;
	double horiz = nn4_horizon(a->nn4);
	double *pred = a->pred;
	double F = 0;
	for(int i = 0; i < n; i++) {
		double N = pred[i];
		double S = x[i] * horiz;
		double E = exp(-N/S);
		grad[i] = -horiz + (horiz + N/x[i]) * E;
		F += N - S + S*E;
	}
	return F;
} /* }}} */

static double opt_probing_budget_constraint(unsigned n, /* {{{ */
		const double *x, double *grad, void *valloc)
{
	double F = -1.0;
	for(int i = 0; i < n; i++) {
		grad[i] = 1;
		F += x[i];
	}
	return F;
} /* }}} */

static void alloc_dump_rates(struct alloc *a, struct timespec tstamp, /* {{{ */
		int ndsts, const uint32_t *dsts, const double *rates)
{
	if(!a->dumpfd) return;
	double now = timespec_todouble(tstamp);
	if(now - a->last_dump < a->dump_period) return;
	cyc_printf(a->dumpfd, "probing rates at %.2f\n", now);
	cyc_file_lock(a->dumpfd);
	for(int i = 0; i < ndsts; i++) {
		char addr[INET_ADDRSTRLEN];
		if(!inet_ntop(AF_INET, &dsts[i], addr, INET_ADDRSTRLEN)) {
			loge(LOG_WARN, __FILE__, __LINE__);
			continue;
		}
		cyc_printf(a->dumpfd, "%s %.8f\n", addr, rates[i]);
	}
	cyc_file_unlock(a->dumpfd);
	a->last_dump = (time_t)now;
} /* }}} */
