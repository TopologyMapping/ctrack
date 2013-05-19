#define _GNU_SOURCE 1
/* _GNU_SOURCE needed for reentrant mutexes. */
#define MAX_PATH_LENGTH 32

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <arpa/inet.h>
#include <pthread.h>

#include "log.h"
#include "path.h"
#include "dtrack.h"
#include "dlist.h"
#include "timespec.h"
#include "alloc.h"
#include "curlpost.h"
#include "cyc.h"

struct remapData {
	uint32_t dst;
	int ttl;
	struct tm *tm;
};

/*****************************************************************************
 * static declarations
 ****************************************************************************/

static void * dtrack_thread(void * vtrack);
static void dtrack_probe_dst(struct dtrack *dt, uint32_t dst);
static void dtrack_sleep(struct dtrack *dt);
static void dtrack_retrace_enqueue(struct dtrack *dt, uint32_t dst, int ttl,
		struct tm *tm);
static void dtrack_retrace_next(struct dtrack *dt);

static void dtrack_iface_add(struct dtrack *dt, const struct path *p);
static void dtrack_iface_delete(struct dtrack *dt, const struct path *p);
static void dtrack_iface2info_free(void *iface, void *info, void *dummy);

static void dtrack_dst2path_free(void *dst, void *path, void *dummy);

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack);
static void dtrack_trace_cb(char *buf, uint32_t dst, int ttl, void *vtrack);

static void dtrack_store_path(const struct dtrack *dt, const struct path *np);
static void dtrack_store_probe(const struct dtrack *dt,
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, const char *status, struct tm *tm);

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
	dt->dstcnt = opts->dstcnt;
	dt->budget = opts->probing_budget;
	dt->minperiod = opts->min_probe_period;
	dt->maxperiod = opts->max_probe_period;
	clock_gettime(CLOCK_REALTIME, &dt->tstamp);
	dt->flags = 0;
	if(opts->skip_tracking) dt->flags |= DTRACK_FLAG_STOP;

	dt->retrace_all = pavl_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_all) goto out;
	dt->retrace_fifo = dlist_create();
	if(!dt->retrace_fifo) goto out_retrace_all;
	dt->retrace_curr = pavl_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_curr) goto out_retrace_fifo;
	dt->pending_probes = 0;
	dt->rmpLogCnt = 0;

	dt->iface2info = map_create(iface_cmp_ip_ttl_data, NULL, NULL);
	if(!dt->iface2info) goto out_retrace_curr;
	dt->dst2path = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->dst2path) goto out_iface2info;
	dt->pathdb = pathdb_create(opts->num_path_aliases);
	if(!dt->pathdb) goto out_dst2path;

	dt->alloc = alloc_create(opts, dt->tstamp);
	if(!dt->alloc) goto out_pathdb;
	dt->prober = prober_create(opts, dtrack_probe_cb, dtrack_trace_cb, dt);
	if(!dt->prober) goto out_alloc;
	dt->seq = seq_create(dt->dstlist, dt->dstcnt);
	if(!dt->seq) goto out_prober;

	dt->newpath_post = NULL;
	if(opts->newpath_post) {
		dt->newpath_post = strdup(opts->newpath_post);
		if(!dt->newpath_post) logea(__FILE__, __LINE__, NULL);
	}
	dt->pathfd = NULL;
	dt->probefd = NULL;
	if(opts->output_pfx) {
		char *pfx = malloc(strlen(opts->output_pfx) + 10);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%spaths", opts->output_pfx);
		dt->pathfd = cyc_init_periodic(pfx, 300);
		if(!dt->pathfd) logea(__FILE__, __LINE__, NULL);
		if(opts->output_probes) {
			sprintf(pfx, "%sprobes", opts->output_pfx);
			dt->probefd = cyc_init_periodic(pfx, 300);
			if(!dt->probefd) logea(__FILE__, __LINE__, NULL);
		}
		free(pfx);
	}

	pthread_mutexattr_t mattr;
	pthread_mutexattr_init(&mattr);
	if(pthread_mutexattr_settype(&mattr, PTHREAD_MUTEX_RECURSIVE_NP)) {
		goto out_newpath;
	}
	pthread_mutex_init(&dt->mutex, &mattr);
	pthread_mutexattr_destroy(&mattr);

	timespec_fromdouble(0.0, &dt->realloc_tstamp);
	timespec_fromdouble(opts->realloc_period, &dt->realloc_period);

	{
		int i;
		struct timespec ten_seconds = {10, 0};
		for(i = 0; i < dt->dstcnt; i++) {
			time_t rawtime;
			struct tm *tm = malloc(sizeof(struct tm));
			time(&rawtime);
			gmtime_r(&rawtime, tm);

			dtrack_retrace_enqueue(dt, dt->dstlist[i], -1, tm);

			free(tm);
		}
		while(map_count(dt->dst2path) < dt->dstcnt) {
			logd(LOG_EXTRA, "%s: init: %d of %d paths traced\n",
				__func__, map_count(dt->dst2path), dt->dstcnt);
			nanosleep(&ten_seconds, NULL);
		}
	}

	clock_gettime(CLOCK_REALTIME, &dt->tstamp);
	if(pthread_create(&dt->thread, NULL,dtrack_thread,dt)) goto out_mutex;

	return dt;

	out_mutex:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pthread_mutex_destroy(&dt->mutex);
	out_newpath:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	if(dt->newpath_post) free(dt->newpath_post);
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
	pavl_destroy(dt->retrace_curr, NULL);
	out_retrace_fifo:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	dlist_destroy(dt->retrace_fifo, NULL);
	out_retrace_all:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pavl_destroy(dt->retrace_all, NULL);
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
	seq_destroy(dt->seq);
	prober_destroy(dt->prober);
	alloc_destroy(dt->alloc);
	pathdb_destroy(dt->pathdb);
	map_destroy(dt->dst2path, dtrack_dst2path_free);
	map_destroy(dt->iface2info, dtrack_iface2info_free);
	pavl_destroy(dt->retrace_curr, pavl_item_free);
	dlist_destroy(dt->retrace_fifo, free);
	pavl_destroy(dt->retrace_all, pavl_item_free);
	free(dt->dstlist);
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
		if(!pavl_find(dt->retrace_all, &dst)) {
			dtrack_probe_dst(dt, dst);
		}

		pthread_mutex_unlock(&dt->mutex);
		dtrack_sleep(dt);
		pthread_mutex_lock(&dt->mutex);
	}

	{
		struct timespec ten_seconds = {10, 0};
		while(pavl_count(dt->retrace_all) > 0 || dt->pending_probes) {
			logd(LOG_EXTRA, "%s: waiting %d traces and %d probes"
					" before exit.\n", __func__,
					pavl_count(dt->retrace_all),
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

	logd(LOG_EXTRA, "%s: ", __func__);
	logip(LOG_EXTRA, dst);
	logd(LOG_EXTRA, "\n");

	struct pavl_traverser trav;
	struct iface *if_min, *if_path, *if_global;
	struct ifinfo *info_min;
	if_min = NULL;
	for(if_path = pavl_t_first(&trav, path_interfaces(p)); if_path;
			if_path = pavl_t_next(&trav)) {
		struct ifinfo *info;
		info = map_find(dt->iface2info, if_path,
				(const void **)&if_global);
		if(if_min == NULL || timespec_cmp(info->tstamp,
					info_min->tstamp) < 0) {
			if_min = if_global;
			info_min = info;
		}
	}

	int flowid = iface_random_flowid(if_min);
	if (iface_ttl(if_min)+1 >= MAX_PATH_LENGTH) {
		logd(LOG_EXTRA, "%s: path too long. Will not probe further than 32 hops"
			, __func__);
	}
	dt->pending_probes++;
	prober_probe(dt->prober, dst, iface_ttl(if_min)+1, flowid);
	info_min->tstamp = dt->tstamp;
} /* }}} */

static void dtrack_sleep(struct dtrack *dt) /* {{{ */
{
	struct timespec now;
	struct timespec aux;
	clock_gettime(CLOCK_REALTIME, &now);
	timespec_fromdouble(1.0/dt->budget, &aux);
	timespec_add(dt->tstamp, aux, &dt->tstamp);
	if(timespec_cmp(dt->tstamp, now) <= 0) {
		logd(LOG_WARN, "%s:%d: late probe.\n", __FILE__, __LINE__);
		return;
	}
	timespec_sub(dt->tstamp, now, &aux);

	logd(LOG_EXTRA, "%s:%d: sleeping\n", __FILE__, __LINE__);
	timespec_logl(LOG_EXTRA, aux);

	nanosleep(&aux, NULL);
} /* }}} */

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid, /* {{{ */
		uint32_t answer_ip, void *vtrack)
{
	struct dtrack *dt = (struct dtrack *)vtrack;

	/* Timestamp stuff */
	time_t rawtime;
	struct tm *tm = malloc(sizeof(struct tm));
	time(&rawtime);
	if(!gmtime_r(&rawtime, tm)) goto out;

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) logea(__FILE__, __LINE__, "bug: probe to untracked destination");

	char *status = "match";
	if(path_check_change(p, ttl-1, flowid, answer_ip)) {
		/* -1 because arrays start counting from zero, routers at 1 */
		status = "change";
		dtrack_retrace_enqueue(dt, dst, ttl-1, tm);
	}
	dtrack_store_probe(dt, p, ttl, flowid, answer_ip, status, tm);

	logd(LOG_INFO, "%s: unlocking\n", __func__);
	dt->pending_probes--;
	pthread_mutex_unlock(&dt->mutex);

	out:
	free(tm);
} /* }}} */

static void dtrack_trace_cb(char *buf, uint32_t dst, int ttl, void *vtrack) /* {{{ */
{
	struct dtrack *dt = (struct dtrack *)vtrack;
	struct path *newpath;
	struct path *oldpath;
	uint32_t *dstptr;
	struct timespec ts;

	newpath = path_create_str_safe(buf, dst);
	if(!newpath) goto out;
	if(buf) free(buf);

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	/* Discards wrong remaprt src */
	if (ttl != -1) {
		oldpath = map_find(dt->dst2path, &dst, NULL);
		path_fix_src(newpath, oldpath);
	}

	dtrack_store_path(dt, newpath);

	assert(dst == path_dst(newpath));
	assert(pavl_find(dt->retrace_curr, &dst));
	dstptr = pavl_assert_delete(dt->retrace_curr, &dst);
	free(dstptr);
	dstptr = pavl_assert_delete(dt->retrace_all, &dst);
	free(dstptr);

	dtrack_iface_add(dt, newpath);
	oldpath = map_delete(dt->dst2path, &dst);
	map_assert_insert(dt->dst2path, path_dstptr(newpath), newpath);
	if(oldpath) {
		dtrack_iface_delete(dt, oldpath);
		path_destroy(oldpath);
	}
	pathdb_alias(dt->pathdb, newpath);
	logd(LOG_EXTRA, "%s: alias %d of %d\n", __func__, path_alias(newpath),
			pathdb_naliases(dt->pathdb, path_dst(newpath)));
	
	alloc_update_path(dt->alloc, dt->tstamp, newpath);

	timespec_sub(dt->tstamp, dt->realloc_tstamp, &ts);
	if(timespec_cmp(ts, dt->realloc_period) > 0) {
		/* checking if initial path mapping is complete: */
		if(map_count(dt->dst2path) == dt->dstcnt) {
			uint32_t *dsts = NULL;
			double *rates = NULL;
			alloc_update_rates(dt->alloc, dt->tstamp, dt->dst2path,
					&dsts, &rates);
			seq_update(dt->seq, dsts, rates, dt->dstcnt);
			dt->realloc_tstamp = dt->tstamp;
			free(dsts);
			free(rates);
		}
	}

	dtrack_retrace_next(dt);
	logd(LOG_INFO, "%s: unlocking\n", __func__);
	pthread_mutex_unlock(&dt->mutex);
	return;

	out:
	logea(__FILE__, __LINE__, "path string could not be parsed.");
	free(buf);
	return;
} /* }}} */

static void dtrack_retrace_enqueue(struct dtrack *dt, uint32_t dst, int ttl,
		struct tm *tm) /* {{{ */
{
	struct remapData *dstptr1, *dstptr2;

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);
	if(pavl_find(dt->retrace_all, &dst)) goto out;
	dstptr1 = malloc(sizeof(struct remapData));
	if(!dstptr1) goto out;
	dstptr2 = malloc(sizeof(struct remapData));
	if(!dstptr2) goto out_ptr1;
	dstptr1->dst = dst; dstptr2->dst = dst;
	dstptr1->ttl = ttl; dstptr2->ttl = ttl;

	dstptr1->tm = malloc(sizeof(struct tm));
	memcpy(dstptr1->tm, tm, sizeof(struct tm));
	dstptr2->tm = malloc(sizeof(struct tm));
	memcpy(dstptr2->tm, tm, sizeof(struct tm));

	pavl_assert_insert(dt->retrace_all, dstptr1);
	dlist_push_right(dt->retrace_fifo, dstptr2);
	dtrack_retrace_next(dt);

	pthread_mutex_unlock(&dt->mutex);
	return;

	out_ptr1:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(dstptr1);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pthread_mutex_unlock(&dt->mutex);
} /* }}} */

static void dtrack_retrace_next(struct dtrack *dt) /* {{{ */
{
	/* dt->mutex must be locked */
	struct remapData *dst;
	if(pavl_count(dt->retrace_curr) >= DTRACK_MAX_PARISTR_INSTANCES) return;
	if(dlist_empty(dt->retrace_fifo)) return;
	dst = dlist_pop_left(dt->retrace_fifo);
	pavl_assert_insert(dt->retrace_curr, dst);
	
	if(dst->ttl == -1) prober_trace(dt->prober, dst->dst, dst->tm);
	else {
		/* Passes old path's hopstr to remaprt */
		char *hopstr = NULL;
		struct path *p = map_find(dt->dst2path, dst, NULL);
		if(!p) {
			logd(LOG_INFO, "%s: can't find path\n", __func__);
			goto out;
		}
		else hopstr = path_tohopstr(p);

		if(strlen(hopstr) < 30) prober_trace(dt->prober, dst->dst, dst->tm);
		else {
			prober_remap(dt->prober, dt->rmpLogCnt, dst->dst, dst->ttl, hopstr, dst->tm);
			
			dt->rmpLogCnt++;
			if(dt->rmpLogCnt > 10) dt->rmpLogCnt = 0;
		}
		free(hopstr);
	}
	return;
	out:
		free(dst->tm);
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
		void *dummy)
{
	iface_destroy(iface);
	free(info);
} /* }}} */

static void dtrack_dst2path_free(void *dst, void *vpath, void *dummy) /* {{{ */
{
	struct path *path = (struct path *)vpath;
	assert(dst == path_dstptr(path));
	path_destroy(path);
} /* }}} */

static void dtrack_store_path(const struct dtrack *dt, /* {{{ */
		const struct path *newpath)
{
	char *pstr = path_tostr(newpath);
	logd(LOG_INFO, "new path: %s\n", pstr);
	if(dt->newpath_post) curl_post(dt->newpath_post, pstr);
	if(dt->pathfd) {
		if(!cyc_printf(dt->pathfd, "%s\n", pstr)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
	free(pstr);
} /* }}} */

static void dtrack_store_probe(const struct dtrack *dt, /* {{{ */
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t answer, const char *status, struct tm *tm)
{
	char dstaddr[INET_ADDRSTRLEN], answeraddr[INET_ADDRSTRLEN];
	char line[4096];
	uint32_t dst = path_dst(p);
	if(!inet_ntop(AF_INET, &dst, dstaddr, INET_ADDRSTRLEN)) goto out;
	if(!inet_ntop(AF_INET, &answer, answeraddr, INET_ADDRSTRLEN)) goto out;
	snprintf(line, 4096, "%s: time=%04d%02d%02d%02d%02d%02d dst=%s ttl=%d flowid=%d resp=%s",
			status, tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, 
			tm->tm_hour, tm->tm_min, tm->tm_sec, dstaddr, (int)ttl, 
			(int)flowid, answeraddr);
	logd(LOG_INFO, "%s\n", line);
	if(dt->probefd) {
		if(!cyc_printf(dt->probefd, "%s\n", line)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
	return;

	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
} /* }}} */
