#define _GNU_SOURCE 1
/* _GNU_SOURCE needed for reentrant mutexes. */
#define MAX_PATH_LENGTH 32

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <arpa/inet.h>
#include <math.h>
#include <unistd.h>
#include <pthread.h>

#include "rmpcost.h"
#include "log.h"
#include "path.h"
#include "dtrack.h"
#include "dlist.h"
#include "timespec.h"
#include "alloc.h"
#include "curlpost.h"
#include "cyc.h"

#define DTRACK_PROBE_STATUS_MATCH 0
#define DTRACK_PROBE_STATUS_CHANGE 1
#define DTRACK_PROBE_REMAP_STATUS_MATCH 2
#define DTRACK_PROBE_REMAP_STATUS_CHANGE 3
#define OVERLAP_MAX_HOPS 50
#define OVERLAP_BUDGET_CHARGE 10
#define OVERLAP_MAX_CHARGE 5
#define REFRESH_OVERLAP_INTERVAL 21600
#define EPOCH_REMAPPED_STATE 'S'
#define EPOCH_PENDING_STATE 'N'
#define DTRACK_MAX_PROBES_PER_LCZHOP 64
#define MAX_NUM_CHAR_IP_ADDRESS 15


/*****************************************************************************
 * static declarations
 ****************************************************************************/
static void * dtrack_thread(void * vtrack);
static void dtrack_probe_dst(struct dtrack *dt, uint32_t dst);
static void dtrack_sleep(struct dtrack *dt);
static void dtrack_retrace_enqueue(struct dtrack *dt, int tools,
	uint32_t dst, uint8_t ttl, const char *timestr,
	uint64_t transaction_id, uint64_t from_transaction_id, int fromremap);

static void dtrack_retrace_next(struct dtrack *dt);

static void dtrack_check_update_rates(struct dtrack *dt);

static void dtrack_iface_add(struct dtrack *dt, const struct path *p);
static void dtrack_iface_delete(struct dtrack *dt, const struct path *p);
static void dtrack_iface2info_free(void *iface, void *info, void *dummy);

static void dtrack_dst2path_free(void *dst, void *path, void *dummy);

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack, char *triggertime);
static void dtrack_trace_cb(char *buf, uint32_t dst, int tool,
		int nprobes, void *vt);
static void dtrack_probe_remap_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack, char *triggertime);

static void dtrack_store_remap_probe(const struct dtrack *dt,
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t hop_resp, int status, const char *timestr,
		uint64_t transaction_id, uint64_t from_transaction_id);

static void dtrack_store_path(const struct dtrack *dt, const struct path *np,
		const char *timestr, const char *type, int nprobes);

static void dtrack_store_probe(const struct dtrack *dt,
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, int status, const char *timestr,
		uint64_t transaction_id, uint64_t from_transaction_id);


static void dtrack_budget_remap_start(struct dtrack *dt, struct probereq *req);
static void dtrack_budget_remap_end(struct dtrack *dt, struct probereq *req,
		int nprobes);

static void dtrack_retrace_overlap(struct path *oldpath,
		struct path *newpath, uint32_t dst, void *vt,
		struct probereq * req);

static char * dtrack_ident_str(void);

static void dtrack_overlap_output(struct intersection* intersections,
		struct path_lczs *pc, void *vt, struct probereq * req, int detection );

static int dtrack_epoch_is_pending(void *vt, uint32_t dst);
static char* dtrack_epoch_remapped_state();
static char* dtrack_epoch_pending_state();
static void dtrack_epoch_set_free(void *key, void *value, void *dummy);

static char* dtrack_process_lcz(struct path *oldpath, struct path *newpath,\
			uint32_t dst, struct path_lczs *pl, int lcz_id, struct dtrack *dt);

static uint32_t* uint32dup(uint32_t uint32);


void dtrack_update_transaction_id(struct dtrack *dt);
/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct dtrack * dtrack_create(const struct opts *opts) /* {{{ */
{
	struct dtrack *dt = malloc(sizeof(struct dtrack));
	if(!dt) logea(__FILE__, __LINE__, NULL);

	dt->dstlist = malloc(opts->dstcnt * sizeof(uint32_t));
	if(!dt->dstlist) logea(__FILE__, __LINE__, NULL);
	memcpy(dt->dstlist, opts->dstlist, opts->dstcnt*sizeof(uint32_t));
	dt->priorize_intersecting_paths = opts->priorize_intersecting_paths;
	dt->dstcnt = opts->dstcnt;
	dt->budget = opts->probing_budget;
	dt->budgetfull = opts->probing_budget;
	dt->budgetctrl = opts->budget_control;
	dt->budgetfix = 0;
	dt->probing_algorithm = opts->probing_algorithm;
	dt->first_ttl = opts->first_ttl;
	dt->minperiod = opts->min_probe_period;
	dt->maxperiod = opts->max_probe_period;
	clock_gettime(CLOCK_REALTIME, &dt->tstamp);
	dt->tools = opts->remap_tools;
	dt->flags = 0;
	dt->overlap_remap = opts->overlap_remap;
	if(opts->skip_tracking) dt->flags |= DTRACK_FLAG_STOP;

	if(opts->homogeneous_rates) {
		dt->flags |= DTRACK_FLAG_HOMOGENEOUS_RATES;
		logd(LOG_WARN, "%s: using homogeneous rates\n", __func__);
	}

	/* Epoch set */
	dt->epoch_lock = 0;
	dt->epoch_set = map_create(map_cmp_uint32, NULL, NULL);
	dt->epoch_pending_stack = 0;

	/* Retrace/Probe identifier */
	dt->transaction_id = opts->start_transaction_id;
	dt->curr_remap_transaction_id = 0;
	dt->retrace_all = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_all) goto out;
	dt->retrace_fifo = dlist_create();
	if(!dt->retrace_fifo) goto out_retrace_all;
	dt->retrace_curr = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_curr) goto out_retrace_fifo;
	dt->pending_probes = 0;
	dt->remap_pending_probes = 0;

	dt->iface2info = map_create(iface_cmp_ip_ttl_data, NULL, NULL);
	if(!dt->iface2info) goto out_retrace_curr;
	dt->dst2path = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->dst2path) goto out_iface2info;
	dt->pathdb = pathdb_create(opts->num_path_aliases);
	if(!dt->pathdb) goto out_dst2path;

	dt->alloc = alloc_create(opts, dt->tstamp);
	if(!dt->alloc) goto out_pathdb;
	dt->prober = prober_create(opts, dtrack_probe_cb, dtrack_trace_cb, dt, 1);
	if(!dt->prober) goto out_alloc;
	dt->remap_prober = prober_create(opts, dtrack_probe_remap_cb, NULL /*not needed*/, dt, 10);
	if(!dt->remap_prober) goto out_alloc;
	dt->seq = seq_create(dt->dstlist, dt->dstcnt);
	if(!dt->seq) goto out_prober;
	dt->rmpcost = rmpcost_create(opts->rmpcost_hist);
	if(!dt->rmpcost) goto out_seq;

	dt->newpath_post = NULL;
	if(opts->newpath_post) {
		dt->newpath_post = strdup(opts->newpath_post);
		if(!dt->newpath_post) logea(__FILE__, __LINE__, NULL);
	}
	dt->pathfd = NULL;
	dt->probefd = NULL;
	if(opts->output_dir) {
		char *pfx = malloc(strlen(opts->output_dir) + 10);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/paths", opts->output_dir);
		dt->pathfd = cyc_init_periodic(pfx, opts->output_rates_period);
		if(!dt->pathfd) logea(__FILE__, __LINE__, NULL);
		if(opts->output_probes) {
			sprintf(pfx, "%s/probes", opts->output_dir);
			dt->probefd = cyc_init_periodic(pfx, opts->output_rates_period);
			if(!dt->probefd) logea(__FILE__, __LINE__, NULL);
		}
		free(pfx);
	}

	/* overlap log */
	dt->remapfd = NULL;
	if(opts->overlap_remap) {
		char *pfx = malloc(strlen(opts->output_dir) + 15);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/probe_remap", opts->output_dir);
		dt->remapfd = cyc_init_periodic(pfx, opts->output_rates_period);
		if(!dt->remapfd) logea(__FILE__, __LINE__, NULL);
		free(pfx);
	}
	dt->lczfd = NULL;
	if(opts->overlap_remap) {
		char *pfx = malloc(strlen(opts->output_dir) + 15);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/lcz", opts->output_dir);
		dt->lczfd = cyc_init_periodic(pfx, opts->output_rates_period);
		if(!dt->remapfd) logea(__FILE__, __LINE__, NULL);
		free(pfx);
	}

	// General MUTEX
	pthread_mutexattr_t mattr;
	pthread_mutexattr_init(&mattr);
	if(pthread_mutexattr_settype(&mattr, PTHREAD_MUTEX_RECURSIVE)) {
		goto out_newpath;
	}
	pthread_mutex_init(&dt->mutex, &mattr);
	pthread_mutexattr_destroy(&mattr);

	// Remap MUTEX
	pthread_mutexattr_t mattr2;
	pthread_mutexattr_init(&mattr2);
	if(pthread_mutexattr_settype(&mattr2, PTHREAD_MUTEX_RECURSIVE)) {
		goto out_newpath;
	}
	pthread_mutex_init(&dt->remap_mutex, &mattr2);
	pthread_mutexattr_destroy(&mattr2);

	timespec_fromdouble(0.0, &dt->realloc_tstamp);
	timespec_fromdouble(opts->realloc_period, &dt->realloc_period);

	dt->initial_rates_updated = 0;
	{
		int i;
		struct timespec ten_seconds = {10, 0};
		for(i = 0; i < dt->dstcnt; i++) {
			char *tstr = dtrack_ident_str();
			dtrack_retrace_enqueue(dt, PROBER_REMAP_SCAMPER,
				dt->dstlist[i], 0, tstr, dt->transaction_id, 0, 0);
			dtrack_update_transaction_id(dt);
			free(tstr);
		}
		pthread_mutex_lock(&dt->mutex);
		while(!dt->initial_rates_updated) {
			logd(LOG_EXTRA, "%s: init: %d of %d paths traced\n",
				__func__, map_count(dt->dst2path), dt->dstcnt);
			pthread_mutex_unlock(&dt->mutex);
			nanosleep(&ten_seconds, NULL);
			pthread_mutex_lock(&dt->mutex);
		}
		pthread_mutex_unlock(&dt->mutex);

	}
	dt->budgetfix = 0;
	assert(fabs(dt->budget - dt->budgetfull) < 1e-6);

	clock_gettime(CLOCK_REALTIME, &dt->tstamp);
	if(pthread_create(&dt->thread, NULL,dtrack_thread,dt)) goto out_mutex;

	srand(time(NULL)); // For events

	return dt;

	out_mutex:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pthread_mutex_destroy(&dt->mutex);
	out_newpath:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	if(dt->newpath_post) free(dt->newpath_post);
	rmpcost_destroy(dt->rmpcost);
	out_seq:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	seq_destroy(dt->seq);
	out_prober:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	prober_destroy(dt->prober);
	out_alloc:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	alloc_destroy(dt->alloc);
	out_pathdb:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pathdb_destroy(dt->pathdb);
	out_dst2path:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	map_destroy(dt->dst2path, NULL);
	out_iface2info:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	map_destroy(dt->iface2info, NULL);
	out_retrace_curr:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	map_destroy(dt->retrace_curr, NULL);
	out_retrace_fifo:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	dlist_destroy(dt->retrace_fifo, NULL);
	out_retrace_all:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	map_destroy(dt->retrace_all, NULL);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(dt->dstlist);
	free(dt);
	return NULL;
} /* }}} */

void dtrack_destroy(struct dtrack *dt) /* {{{ */
{
	int i;
	void *r;
	dt->flags |= DTRACK_FLAG_STOP;
	i = pthread_join(dt->thread, &r);
	if(i || r != 0) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(pthread_mutex_destroy(&dt->mutex)) {
		loge(LOG_DEBUG, __FILE__, __LINE__);
	}

	if(dt->probefd) cyc_destroy(dt->probefd);
	if(dt->pathfd) cyc_destroy(dt->pathfd);
	if(dt->newpath_post) free(dt->newpath_post);
	rmpcost_destroy(dt->rmpcost);
	seq_destroy(dt->seq);
	prober_destroy(dt->prober);
	alloc_destroy(dt->alloc);
	pathdb_destroy(dt->pathdb);
	map_destroy(dt->dst2path, dtrack_dst2path_free);
	map_destroy(dt->iface2info, dtrack_iface2info_free);
	map_destroy(dt->retrace_curr, prober_request_destroy_map);
	dlist_destroy(dt->retrace_fifo, free);
	map_destroy(dt->retrace_all, prober_request_destroy_map);
	map_destroy(dt->epoch_set, dtrack_epoch_set_free);
	free(dt->dstlist);
	free(dt->overlap_budget);
	free(dt);
} /* }}} */

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void * dtrack_thread(void * vtrack) /* {{{ */
{
	logd(LOG_INFO, "%s starting\n", __func__);
	struct dtrack *dt = (struct dtrack *)vtrack;
	if(pthread_mutex_lock(&dt->mutex)) goto out;
	while(!(dt->flags & DTRACK_FLAG_STOP)) {
		uint32_t dst = seq_pop(dt->seq);

		if(!map_find(dt->retrace_all, &dst, NULL)) {
			dtrack_probe_dst(dt, dst);
		}

		dtrack_sleep(dt);
	}

	{
		struct timespec ten_seconds = {10, 0};
		while(map_count(dt->retrace_all) > 0 || dt->pending_probes) {
			logd(LOG_EXTRA, "%s: waiting %d traces and %d probes"
					" before exit.\n", __func__,
					map_count(dt->retrace_all),
					dt->pending_probes);
			pthread_mutex_unlock(&dt->mutex);
			nanosleep(&ten_seconds, NULL);
			pthread_mutex_lock(&dt->mutex);
		}
	}
	pthread_mutex_unlock(&dt->mutex);
	logd(LOG_INFO, "%s exiting\n", __func__);

	pthread_exit(0);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pthread_exit(0);
} /* }}} */

static void dtrack_probe_dst(struct dtrack *dt, uint32_t dst) /* {{{ */
{
	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) logea(__FILE__, __LINE__, "probing untracked destination");

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';
	logd(LOG_EXTRA, "%s: %s\n", __func__, addr);

	struct iface *iffmin = NULL;
	struct ifinfo *iiffmin = NULL;
	if(dt->probing_algorithm == 1){ /* per-hop */

		int next_hop = path_nexthop(p);
		logd(LOG_EXTRA, "%s: nexthop: %d\n", __func__, next_hop);
		struct pathhop *hop = path_get_pathhop(p, next_hop);
		if(!hop) goto out_toolong;
		iffmin = pathhop_iffmin(hop);
        char *iffmin_str = iface_tostr(iffmin);
		logd(LOG_EXTRA, "%s: iffmin: %s\n", __func__, iffmin_str);
        free(iffmin_str);

		// Sends a probe beyond the path length if path does not
		// reach the destination.
		if((path_flags(p) & PATH_FLAG_NO_REACHABILITY) && (next_hop == path_length(p)-1)){
			dt->pending_probes++;
			int delta = rand() % (MAX_PATH_LENGTH - path_length(p));
			if(delta < 0) delta = 0;
			int ttl_beyond = path_length(p) + delta;
			char *timestr = dtrack_ident_str();
			prober_probe(dt->prober, dst, ttl_beyond + dt->first_ttl , 0, timestr);
			free(timestr);
		}

	} else if(dt->probing_algorithm == 0){ /* per-link */

		struct pavl_traverser trav;
		struct iface *ciff = pavl_t_first(&trav, path_interfaces(p));
		for(; ciff; ciff = pavl_t_next(&trav)) {
			struct ifinfo *info;
			struct iface *iff;
			info = map_find(dt->iface2info, ciff, (const void **)&iff);
			if(iffmin == NULL || timespec_cmp(info->tstamp,
							iiffmin->tstamp) < 0) {
				iffmin = iff;
				iiffmin = info;
			}
		}
	}

	if(!iffmin) goto out_tooshort;
	int flowid = iface_random_flowid(iffmin);
	if(iface_ttl(iffmin)+1 >= MAX_PATH_LENGTH) goto out_toolong;
	dt->pending_probes++;
	char *timestr = dtrack_ident_str();
	prober_probe(dt->prober, dst, iface_ttl(iffmin) + dt->first_ttl, flowid, timestr);
	free(timestr);
	if(dt->probing_algorithm == 0 && iiffmin) iiffmin->tstamp = dt->tstamp;
	if(dt->probing_algorithm == 1) iface_update_tstamp(iffmin, dt->tstamp);

	return;

	out_toolong:
	logd(LOG_EXTRA, "%s: path too long\n", __func__);
	return;
	out_tooshort:
	logd(LOG_EXTRA, "%s: path too short\n", __func__);
	return;
} /* }}} */

static void dtrack_sleep(struct dtrack *dt) /* {{{ */
{
	struct timespec now;
	struct timespec aux;
	if(dt->budgetctrl && dt->budgetfix > 1) {
		dt->budgetfix--;
		logd(LOG_INFO, "%s: issuing surplus probe; budgetfix %.3f\n",
				__func__, dt->budgetfix);
		return;
	}
	while(dt->budgetctrl && dt->budgetfix < -1) {
		dt->budgetfix++;
		logd(LOG_INFO, "%s: paying off budget debt; budgetfix %.3f\n",
				__func__, dt->budgetfix);
		timespec_fromdouble(1.0/dt->budget, &aux);
		timespec_add(dt->tstamp, aux, &dt->tstamp);
		clock_gettime(CLOCK_REALTIME, &now);
		if(timespec_cmp(dt->tstamp, now) <= 0) continue;
		timespec_sub(dt->tstamp, now, &aux);
		pthread_mutex_unlock(&dt->mutex);
		logd(LOG_EXTRA, "%s:%d: sleeping\n", __FILE__, __LINE__);
		timespec_logl(LOG_EXTRA, aux);
		nanosleep(&aux, NULL);
		pthread_mutex_lock(&dt->mutex);
	}

	double budget = dt->budgetctrl ? dt->budget : dt->budgetfull;
	timespec_fromdouble(1.0/budget, &aux);
	timespec_add(dt->tstamp, aux, &dt->tstamp);
	clock_gettime(CLOCK_REALTIME, &now);
	if(timespec_cmp(dt->tstamp, now) <= 0) {
		logd(LOG_WARN, "%s:%d: late probe.\n", __FILE__, __LINE__);
		return;
	}
	timespec_sub(dt->tstamp, now, &aux);

	pthread_mutex_unlock(&dt->mutex);
	logd(LOG_EXTRA, "%s:%d: sleeping\n", __FILE__, __LINE__);
	timespec_logl(LOG_EXTRA, aux);
	nanosleep(&aux, NULL);
	pthread_mutex_lock(&dt->mutex);
} /* }}} */

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid, /*{{{*/
		uint32_t answer_ip, void *vtrack, char *triggertime)
{
	struct dtrack *dt = (struct dtrack *)vtrack;
	ttl -= dt->first_ttl; /* arrays start counting from zero, routers at 1 */

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) goto out_nopath;

	int status = DTRACK_PROBE_STATUS_MATCH;
	if(path_check_change(p, ttl, flowid, answer_ip)) {
		status = DTRACK_PROBE_STATUS_CHANGE;
		char *timestr = dtrack_ident_str();
		dtrack_retrace_enqueue(dt, dt->tools, dst, ttl + dt->first_ttl, timestr,
			dt->transaction_id, 0, 0);
		free(timestr);
	}
	dtrack_store_probe(dt, p, ttl + dt->first_ttl, flowid, answer_ip, status, triggertime,
			dt->transaction_id, 0);

	dtrack_update_transaction_id(dt);
	dt->pending_probes--;

	logd(LOG_INFO, "%s: unlocking\n", __func__);
	pthread_mutex_unlock(&dt->mutex);

	return;

	char addr[INET_ADDRSTRLEN] = "0.0.0.0";
	out_nopath:
	inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN);
	logd(LOG_DEBUG, "%s: probe to untracked dst %s\n", __func__, addr);
} /* }}} */


static void dtrack_trace_cb(char *buf, uint32_t dst, int tool,/*{{{*/
		int nprobes, void *vt)
{
	struct dtrack *dt = (struct dtrack *)vt;

	assert(buf);
	struct path *newpath = path_create_str_safe(buf, dst);
	assert(newpath && dst == path_dst(newpath));
	free(buf);

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	struct probereq *req = map_find(dt->retrace_curr, &dst, NULL);
	assert(req && (tool & req->request) && (tool & req->pending));

	path_set_id(newpath, req->transaction_id);
	path_set_fromid(newpath, req->from_transaction_id);
	dtrack_update_transaction_id(dt);

	if(tool == PROBER_REMAP_REMAPRT) {
		//struct path *oldpath = map_find(dt->dst2path, &dst, NULL);
		//path_fix_src(newpath, oldpath);
		dtrack_store_path(dt, newpath, req->timestr, "remaprt", nprobes);
	} else {
		dtrack_store_path(dt, newpath, req->timestr, "scamper", nprobes);
	}
	req->pending &= ~tool;

	if((req->request & PROBER_REMAP_SCAMPER) &&
			(tool != PROBER_REMAP_SCAMPER)) goto out;

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	   inet_ntop(AF_INET, &(req->dst), dst_str, INET_ADDRSTRLEN);

	struct path *oldpath = map_delete(dt->dst2path, &dst);

	assert(oldpath || tool == PROBER_REMAP_SCAMPER); /* first run */

	if((dt->overlap_remap) && (oldpath) && !(dt->epoch_pending_stack) \
			&& !(dt->remap_pending_probes)){
		dt->curr_remap_transaction_id = path_get_id(newpath);
		logd(LOG_INFO, "%s: epoch detected: dst=%s\n", __func__, dst_str);
		struct path *oldpath_copy = path_create_copy(oldpath);
		struct path *newpath_copy = path_create_copy(newpath);
		dtrack_retrace_overlap(oldpath_copy, newpath_copy, dst, vt, req);
		path_destroy(oldpath_copy);
		path_destroy(newpath_copy);
	}

	if(oldpath) {
		dtrack_iface_delete(dt, oldpath);
		path_destroy(oldpath);
	}

	map_assert_insert(dt->dst2path, path_dstptr(newpath), newpath);
	dtrack_iface_add(dt, newpath);
	pathdb_alias(dt->pathdb, newpath);
	logd(LOG_EXTRA, "%s: alias %d of %d (epoch=%d)\n", __func__, path_alias(newpath),
			pathdb_naliases(dt->pathdb, path_dst(newpath)), dt->epoch_pending_stack);

	alloc_update_path(dt->alloc, dt->tstamp, newpath);
	dtrack_check_update_rates(dt);
	dtrack_budget_remap_end(dt, req, nprobes);

	dtrack_retrace_next(dt);

	out:
	/* For epoch in execution */
	if(dtrack_epoch_is_pending(vt, dst)){
		char *ret = map_replace(dt->epoch_set, &dst,
				dtrack_epoch_remapped_state());
		assert(*ret == EPOCH_PENDING_STATE);
		free(ret);
		if(dt->epoch_pending_stack == 1){
			map_destroy(dt->epoch_set, dtrack_epoch_set_free);
			dt->epoch_set = map_create(map_cmp_uint32, NULL, NULL);
		}
		dt->epoch_pending_stack--;
		logd(LOG_INFO, "%s: epoch remap: path=%s remaining=%d\n",
				__func__, dst_str, dt->epoch_pending_stack);
	}

	if(!req->pending) {
		map_assert_delete(dt->retrace_curr, &dst);
		map_assert_delete(dt->retrace_all, &dst);
		prober_request_destroy(req);
	}
	logd(LOG_INFO, "%s: unlocking\n", __func__);
	pthread_mutex_unlock(&dt->mutex);
	return;
} /* }}} */

static void dtrack_retrace_overlap(struct path *oldpath, /* {{{ */
		struct path *newpath, uint32_t dst, void *vt,
		struct probereq * req)
{
	/* mutex is already locked */

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";

	inet_ntop(AF_INET, &(req->dst), dst_str, INET_ADDRSTRLEN);
	logd(LOG_INFO,"%s: Start overlap %s\n", __func__, dst_str);

	struct dtrack *dt = (struct dtrack *)vt;

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

	struct path_lczs *pl = path_diff(oldpath, newpath, flags);
	int num_lczs = path_num_lczs(pl);

	// No changes found
	if(num_lczs == 0){
		if(!cyc_printf(dt->lczfd, "%"PRIu64",%"PRIu64",0 -\n", path_get_id(oldpath),
				 path_get_id(newpath))){
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
		path_lczs_destroy(pl);
		return;
	}

	// Process each LCZ
	for(int i=0; i < num_lczs; i++){

		char *outstr = dtrack_process_lcz(oldpath, newpath, dst, pl, i, dt);

		if(!cyc_printf(dt->lczfd, "%s\n", outstr)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}

		free(outstr);
	}
	path_lczs_destroy(pl);
	return;
} /* }}} */

static char* dtrack_process_lcz(struct path *oldpath, struct path *newpath,
			uint32_t dst, struct path_lczs *pl, int lcz_id, struct dtrack *dt){

	int *hops_old = path_lcz_hops_old(pl, lcz_id);
	int len_old = path_lcz_len_old(pl, lcz_id);

	// Logging
	int max_chars = (dt->dstcnt)*(MAX_NUM_CHAR_IP_ADDRESS+25)+250;
	char *outstr = (char*)malloc(max_chars*sizeof(char));
	char *outstrcnt = outstr;

	outstrcnt += sprintf(outstrcnt, "%"PRIu64",%"PRIu64",%d ",
			path_get_id(oldpath), path_get_id(newpath), lcz_id);
	for(int j = 0; j < len_old; j++)
		outstrcnt += sprintf(outstrcnt, "%d,", hops_old[j]+dt->first_ttl+1);
	sprintf(outstrcnt-1, " ");

	// Choose a random destination
	int available_dsts_size = dt->dstcnt;
	int *probes_per_lczhop = (int*)malloc(len_old*sizeof(int));
	uint32_t *available_dsts = (uint32_t*)malloc(dt->dstcnt*sizeof(uint32_t));

	for(int j = 0; j < len_old; j++)
		probes_per_lczhop[j] = 0;
	for(int j = 0; j < dt->dstcnt; j++)
		available_dsts[j] = dt->dstlist[j];

	for(int j = 0; j < dt->dstcnt; j++) {

		// Choose a random destination
		int random_dst_idx = rand()%(available_dsts_size);
		uint32_t random_dst = available_dsts[random_dst_idx];

		// Remove the random destination from available_dsts
		available_dsts[random_dst_idx] = available_dsts[available_dsts_size-1];
		available_dsts_size--;

		// Recover the latest path of the random destination
		struct path *p = map_find(dt->dst2path, &random_dst, NULL);

		// Check if path exists
		if((random_dst == dst) || !p) continue;

		char random_dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
		inet_ntop(AF_INET, &random_dst, random_dst_str, INET_ADDRSTRLEN);

		// Verifies intersection with LCZ
		for(int i = len_old-1; i >= 0; i--) {

			int ttl_changed = hops_old[i];

			// Verifies if the algorithm reaches the max number of probes sent to a possible router
			if(probes_per_lczhop[i] == DTRACK_MAX_PROBES_PER_LCZHOP) continue;

			// Split at source
			assert(ttl_changed != -1); // TODO: It does not occur anymore
			if(ttl_changed == -1){assert(i == 0); continue;}

			// Check if path joined at end.
			struct pathhop *hop = path_get_pathhop(oldpath, ttl_changed);
			if(!hop) continue;

			/* Do not overlap stars */
			if(pathhop_star(hop)) continue;

			/* Verify overlap */
			uint32_t ip = path_detect_overlap(p, hop);

			/* If UINT32_MAX is found, no overlap occured*/
			if(ip == UINT32_MAX) continue;

			// We use the same flowid as before
			int flowid = iface_random_flowid(iface_ip(p, ip));
			int ttl_overlap = iface_ttl(iface_ip(p, ip));

			// Send a probe
			logd(LOG_INFO, "%s: locking remap_mutex\n", __func__);
			pthread_mutex_lock(&dt->remap_mutex);

			char *timestr = dtrack_ident_str();
			prober_probe(dt->remap_prober, random_dst, ttl_overlap + dt->first_ttl, flowid, timestr);
			free(timestr);
			dt->remap_pending_probes++;

			logd(LOG_INFO,"%s: epoch: probe sent to dst=%s ttl=%d\n",
					__func__, random_dst_str, ttl_overlap + dt->first_ttl);

			outstrcnt += sprintf(outstrcnt, "%"PRIu64",%s,%d,%d,%d|", path_get_id(p),\
					random_dst_str, ttl_changed + dt->first_ttl, ttl_overlap + dt->first_ttl, flowid);

			logd(LOG_INFO, "%s: unlocking remap_mutex\n", __func__);
			pthread_mutex_unlock(&dt->remap_mutex);

			// Update the number of probes sent to a possible router
			probes_per_lczhop[i]++;

			//Skip all hops from current LCZ once a probe was sent to dst.
			break;
		}
		int stop_probing = 1;
		for(int i = len_old-1; i >= 0; i--) {
			if(probes_per_lczhop[i] < DTRACK_MAX_PROBES_PER_LCZHOP){
				stop_probing = 0;
				break;
			}
		}
		if(stop_probing) break;
	}
	outstrcnt += sprintf(outstrcnt-1, " ");
	for(int j = 0; j < len_old; j++) {
		outstrcnt += sprintf(outstrcnt, "%d,", probes_per_lczhop[j]);
		assert(hops_old[j] >=  0);
	}
	sprintf(outstrcnt-1, " ");
	free(probes_per_lczhop);
	free(available_dsts);

	return outstr;
}

static void dtrack_probe_remap_cb(uint32_t dst, uint8_t ttl, uint8_t flowid, /*{{{*/
		uint32_t answer_ip, void *vtrack, char *triggertime){

	struct dtrack *dt = (struct dtrack *)vtrack;
	ttl -= dt->first_ttl; /* arrays start counting from zero, routers at 1 */

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);

	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) goto out_nopath;

	logd(LOG_INFO, "%s: locking mutex\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	/* If a probe sent by remap to an intersecting path detects a
	 change, we add the dst to epoch that guarantees no recursion
	 in a detection! */

	int status = DTRACK_PROBE_REMAP_STATUS_MATCH;
	if(path_check_change(p, ttl, flowid, answer_ip)){

		status = DTRACK_PROBE_REMAP_STATUS_CHANGE;
		if(!map_find(dt->epoch_set, &dst, NULL)){

			map_assert_insert(dt->epoch_set, uint32dup(dst),
					dtrack_epoch_pending_state());
			dt->epoch_pending_stack++;

			/* If dst is in queue, update its parent with the id of
			   of the probe. To recover the LCZ that activated the
			   remapping, just get the probe's parent */
			if(map_find(dt->retrace_all, &dst, NULL)){
				status = DTRACK_PROBE_REMAP_STATUS_CHANGE+1;

				/* Indicates if a probe triggers */
				struct probereq *req = map_find(dt->retrace_all, &dst, NULL);
				assert(req->from_transaction_id == 0);
				req->from_transaction_id = dt->transaction_id;

				/* Prioritize the remapping of dst */
				if(dt->priorize_intersecting_paths){
					req = dlist_find_remove(dt->retrace_fifo, req,
						prober_request_cmp_dst, NULL);
					if(!req) assert(map_find(dt->retrace_curr, &dst, NULL));
					else dlist_push_left(dt->retrace_fifo, req);
				}

			/* A remap that has the same id of the probe was triggered by
				the probe sent by an event */
			} else {
				status = DTRACK_PROBE_REMAP_STATUS_CHANGE+2;
				char *timestr = dtrack_ident_str();
				dtrack_retrace_enqueue(dt, dt->tools, dst, ttl + dt->first_ttl, timestr,
						dt->transaction_id, dt->transaction_id, 1);
				free(timestr);

				/* Prioritize the remapping of dst */
				if(dt->priorize_intersecting_paths){
					struct probereq *req = dlist_find_remove(dt->retrace_fifo, req,
						prober_request_cmp_dst, NULL);
					if(!req) assert(map_find(dt->retrace_curr, &dst, NULL));
					else dlist_push_left(dt->retrace_fifo, req);
				}
			}
		}
	}

	logd(LOG_INFO,"%s: epoch: probe arrived id=%" PRIu64 " dst=%s ttl=%d status=%d\n",
			__func__, dt->transaction_id, dst_str, ttl+dt->first_ttl, status);

	dtrack_store_remap_probe(dt, p, ttl+dt->first_ttl, flowid, answer_ip, status,
			triggertime, dt->transaction_id, dt->curr_remap_transaction_id);

	dtrack_update_transaction_id(dt);
	dt->remap_pending_probes--;

	logd(LOG_INFO, "%s: unlocking mutex\n", __func__);
	pthread_mutex_unlock(&dt->mutex);

	return;

	out_nopath:
	logd(LOG_DEBUG, "%s: ERROR: probe to untracked dst %s\n", __func__, dst_str);
	dt->remap_pending_probes--; // Avoid infinite loop on dtrack_retrace_overlap
} /* }}} */

static void dtrack_store_remap_probe(const struct dtrack *dt, /* {{{ */
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t hop_resp, int status, const char *triggertime,
		uint64_t transaction_id, uint64_t from_transaction_id)
{
	char *timestr_store = dtrack_ident_str();
	char daddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char haddr_resp[INET_ADDRSTRLEN] = "0.0.0.0";
	char line[4096];
	uint32_t dst = path_dst(p);
	inet_ntop(AF_INET, &dst, daddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &hop_resp, haddr_resp, INET_ADDRSTRLEN);
	snprintf(line, 4096, "change=%d t_enq=%s t_sto=%s dst=%s"
			" ttl=%d flow=%d resp=%s",
			status, triggertime, timestr_store, daddr, (int)ttl,
			(int)flowid, haddr_resp);
	logd(LOG_INFO, "%s\n", line);
	if(dt->probefd) {
		if(!cyc_printf(dt->remapfd, "%" PRIu64 " %" PRIu64 " %s\n",
			transaction_id, from_transaction_id, line)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
	free(timestr_store);
	return;
} /* }}} */

static void dtrack_retrace_enqueue(struct dtrack *dt, int tools, /*{{{*/
		uint32_t dst, uint8_t ttl, const char *timestr,
		uint64_t transaction_id, uint64_t from_transaction_id, int from_remap)
{
	/* A retrace request came from remap (probe_remap_cb) already has dt->mutex
		locked. We need to test to avoid deadlock and lock the proper mutex.*/
	if(from_remap == 1) pthread_mutex_lock(&dt->remap_mutex);
	else pthread_mutex_lock(&dt->mutex);

	if(map_find(dt->retrace_all, &dst, NULL)) goto out;

	struct path *p = map_find(dt->dst2path, &(dst), NULL);
	assert(p || tools == PROBER_REMAP_SCAMPER);

	struct probereq *req;
	if(tools == PROBER_REMAP_SCAMPER || path_length(p) <= 4) {
		req = prober_request_create(PROBER_REMAP_SCAMPER,
			dst, ttl /*ignored*/, timestr, NULL,
			transaction_id, from_transaction_id);

	} else {
		assert(PROBER_REMAP_REMAPRT & tools);
		char *hopstr = path_tohopstr(p);
		req = prober_request_create(tools, dst, ttl, timestr,
				hopstr, transaction_id, from_transaction_id);
		free(hopstr);
	}

	map_assert_insert(dt->retrace_all, &(req->dst), req);

	/* A retrace request came from remap has priority. */
	if(from_remap == 1) dlist_push_left(dt->retrace_fifo, req);
	else dlist_push_right(dt->retrace_fifo, req);
	dtrack_retrace_next(dt);

	out:
	if(from_remap == 1) pthread_mutex_unlock(&dt->remap_mutex);
	else pthread_mutex_unlock(&dt->mutex);
} /* }}} */

static void dtrack_retrace_next(struct dtrack *dt) /* {{{ */
{
	/* dt->mutex must be locked */
	if(map_count(dt->retrace_curr) >= DTRACK_SCAMPER_INSTANCES) return;
	if(dlist_empty(dt->retrace_fifo)) return;
	struct probereq *req = dlist_pop_left(dt->retrace_fifo);
	dtrack_budget_remap_start(dt, req);
	map_assert_insert(dt->retrace_curr, &(req->dst), req);
	prober_remap(dt->prober, req);
	return;
} /* }}} */

static void dtrack_budget_remap_start(struct dtrack *dt,/*{{{*/
		struct probereq *req)
{
	struct rmpdata *rd = malloc(sizeof(struct rmpdata));
	if(!rd) logea(__FILE__, __LINE__, NULL);
	req->data = rd;
	clock_gettime(CLOCK_REALTIME, &rd->start);
	rd->rate = rmpcost_rate(dt->rmpcost);
	/* minimum probing rate of once per minute so the main loop runs */
	double maxrate = dt->budget - 0.017;
	if(maxrate < 0) maxrate = 0;
	rd->rate = (rd->rate > maxrate) ? maxrate : rd->rate;
	rd->nprobes = 0;
	timespec_fromdouble(0.0, &rd->end);
	dt->budget -= rd->rate;
	assert(dt->budget - 0.016 > 0);
	dt->budgetfix -= timespec_sub_double(dt->tstamp, rd->start) * rd->rate;
}/*}}}*/

static void dtrack_budget_remap_end(struct dtrack *dt,/*{{{*/
		struct probereq *req, int nprobes)
{
	/* must have dt->mutex locked */
	struct rmpdata *rd = req->data;
	clock_gettime(CLOCK_REALTIME, &rd->end);
	rd->nprobes = nprobes;
	rmpcost_add(dt->rmpcost, rd);
	double savings = timespec_sub_double(rd->end, rd->start) * rd->rate;
	dt->budgetfix += savings - (double)nprobes;
	dt->budgetfix += timespec_sub_double(dt->tstamp, rd->end) * rd->rate;
	dt->budget += rd->rate;
	if(dt->budget > dt->budgetfull) dt->budget = dt->budgetfull;
	logd(LOG_INFO, "%s: saved %.3f probes (rate %.3f), used %d\n",
			__func__, savings, rd->rate, nprobes);
	logd(LOG_INFO, "%s: budget %.3f budgetfix %.3f\n",
			__func__, (float)dt->budget, (float)dt->budgetfix);
	free(rd);
}/*}}}*/

static void dtrack_check_update_rates(struct dtrack *dt) /* {{{ */
{
	/* requires dt->mutex to be locked */
	/* requires dt->tstamp to be updates */
	if(map_count(dt->dst2path) < (size_t)dt->dstcnt) {
		/* initial map is incomplete. */
		return;
	}

	struct timespec ts;
	timespec_sub(dt->tstamp, dt->realloc_tstamp, &ts);
	if(timespec_cmp(ts, dt->realloc_period) < 0) {
		/* not time to reallocate rates yet */
		return;
	}

	uint32_t *dsts = NULL;
	double *rates = NULL;
	if((dt->flags & DTRACK_FLAG_HOMOGENEOUS_RATES) &&
			seq_gen(dt->seq) > 0) {
		logd(LOG_DEBUG, "%s: reusing homogeneous rates\n", __func__);
		return;
	} else {
		alloc_update_rates(dt->alloc, dt->tstamp, dt->dst2path,
				&dsts, &rates);
	}
	seq_update(dt->seq, dsts, rates, dt->dstcnt);
	dt->realloc_tstamp = dt->tstamp;
	free(dsts);
	free(rates);
	dt->initial_rates_updated = 1;
} /* }}} */

static void dtrack_iface_add(struct dtrack *dt, /* {{{ */
		const struct path *p)
{
	struct pavl_traverser t;
	struct iface *i, *newif;
	for(i = pavl_t_first(&t, path_interfaces(p)); i; i= pavl_t_next(&t)) {
		struct ifinfo *info = map_find(dt->iface2info, i, NULL);
		if(!info) {
			newif = iface_create_copy(i);
			if(!newif) logea(__FILE__, __LINE__, NULL);
			info = malloc(sizeof(struct ifinfo));
			if(!info) logea(__FILE__, __LINE__, NULL);
			info->refs = 0;
			map_assert_insert(dt->iface2info, newif, info);
		}
		info->refs++;
		info->tstamp = path_tstamp(p);
	}
	return;
} /* }}} */

static void dtrack_iface_delete(struct dtrack *dt, /* {{{ */
		const struct path *p)
{
	struct pavl_traverser t;
	struct iface *i, *oldif;
	for(i = pavl_t_first(&t, path_interfaces(p)); i; i = pavl_t_next(&t)) {
		struct ifinfo *info = map_find(dt->iface2info, i,
				(const void **)&oldif);
		assert(info);
		info->refs--;
		if(info->refs == 0) {
			map_assert_delete(dt->iface2info, oldif);
			iface_destroy(oldif);
			free(info);
		}
	}

	return;
} /* }}} */

static void dtrack_iface2info_free(void *iface, void *info, /* {{{ */
		void *_dummy)
{
	iface_destroy(iface);
	free(info);
} /* }}} */

static void dtrack_dst2path_free(void *dst, void *vpath, void *_dummy) /* {{{ */
{
	struct path *path = (struct path *)vpath;
	assert(dst == path_dstptr(path));
	path_destroy(path);
} /* }}} */

static void dtrack_store_path(const struct dtrack *dt, /* {{{ */
		const struct path *newpath, const char *timestr,
		const char *tool, int nprobes)
{
	char *pstr = path_tostr(newpath);
	char *timestr_store = dtrack_ident_str();
	logd(LOG_INFO, "new path: %s\n", pstr);
	if(dt->newpath_post) curl_post(dt->newpath_post, pstr);
	if(dt->pathfd) {
			if(!cyc_printf(dt->pathfd, "%d %" PRIu64 " %" PRIu64 " %s %s %s %s\n",
				nprobes, path_get_id(newpath), path_get_fromid(newpath), timestr,\
				timestr_store, tool, pstr))
				loge(LOG_DEBUG, __FILE__, __LINE__);
	}
	free(timestr_store);
	free(pstr);
} /* }}} */

static void dtrack_store_probe(const struct dtrack *dt, /* {{{ */
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t hop, int status, const char *timestr,
		uint64_t transaction_id, uint64_t from_transaction_id)
{
	char *timestr_store = dtrack_ident_str();
	char daddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char haddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char line[4096];
	uint32_t dst = path_dst(p);
	inet_ntop(AF_INET, &dst, daddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &hop, haddr, INET_ADDRSTRLEN);
	snprintf(line, 4096, "change=%d t_enq=%s t_sto=%s dst=%s"
			" ttl=%d flow=%d resp=%s",
			status, timestr, timestr_store, daddr, (int)ttl,
			(int)flowid, haddr);
	logd(LOG_INFO, "%s\n", line);
	if(dt->probefd) {
		if(!cyc_printf(dt->probefd, "%" PRIu64 " %" PRIu64 " %s\n",
			transaction_id, from_transaction_id, line)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
	free(timestr_store);
	return;
} /* }}} */

void dtrack_update_transaction_id(struct dtrack *dt){ /* {{{ */
	dt->transaction_id++;
	if(dt->transaction_id <= 0) {
		dt->transaction_id = 1;
		logd(LOG_INFO, "transaction_id reseted!\n");
	}
	logd(LOG_INFO, "new_transaction_id %" PRIu64 "\n", dt->transaction_id);
} /* }}} */


static char * dtrack_ident_str(void)/*{{{*/
{
	struct tm gmtm;
	time_t timett = time(NULL);
	gmtime_r(&timett, &gmtm);
	char *ident = malloc(256);
	if(!ident) logea(__FILE__, __LINE__, NULL);
	strftime(ident, 256, "%Y%m%d%H%M%S", &gmtm);
	return ident;
}/*}}}*/

static int dtrack_epoch_is_pending(void *vt, uint32_t dst) /* {{{ */
{
	struct dtrack *dt = (struct dtrack *)vt;
	if(!map_find(dt->epoch_set, &dst, NULL)) return 0;
	char *state = (char*)map_find(dt->epoch_set, &dst, NULL);
	if(*state == EPOCH_PENDING_STATE) return 1;
	return 0;
} /* }}} */

static char* dtrack_epoch_remapped_state() /* {{{ */
{
	char *state_ptr = (char*)malloc(sizeof(char));
	*state_ptr = EPOCH_REMAPPED_STATE;
	return state_ptr;
} /* }}} */

static char* dtrack_epoch_pending_state() /* {{{ */
{
	char *state_ptr = (char*)malloc(sizeof(char));
	*state_ptr = EPOCH_PENDING_STATE;
	return state_ptr;
} /* }}} */

static void dtrack_epoch_set_free(void *key, void *value, /* {{{ */
		void *dummy)
{
	free((uint32_t*)key);
	free((char*)value);
} /* }}} */

static uint32_t* uint32dup(uint32_t uint32) /* {{{ */
{
	uint32_t *uint32_ptr = (uint32_t*)malloc(sizeof(uint32_t));
	*uint32_ptr = uint32;
	return uint32_ptr;
} /* }}} */

