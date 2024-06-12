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
#define MIN_SEC_BETWEEN_REMAPS 300

#define NO_ROUTING_EVENT 0
#define DEFAULT_FLOWID 1

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct eventreq {
	struct path *oldpath;
	struct path *newpath;
	uint32_t dst;
	char *timestr;
};

static void * dtrack_thread(void * vtrack);
static void * dtrack_thread_alloc(void * vtrack);
static void dtrack_probe_dst(struct dtrack *dt, uint32_t dst);
static void dtrack_sleep(struct dtrack *dt);
static void dtrack_retrace_enqueue(struct dtrack *dt, int tool,
	uint32_t dst, uint8_t ttl, const char *timestr);

static void dtrack_retrace_next(struct dtrack *dt);

static void dtrack_check_update_rates(struct dtrack *dt);

static void dtrack_iface_add(struct dtrack *dt, struct path *p);
static void dtrack_iface_delete(struct dtrack *dt, struct path *p);
static void dtrack_iface_add_ev(struct dtrack *dt, struct path *p);
static void dtrack_iface_delete_ev(struct dtrack *dt, struct path *p);
static void dtrack_iface2info_free(void *iface, void *info, void *dummy);

static void dtrack_dst2path_free(void *dst, void *path, void *dummy);

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack, char *triggertime, uint64_t id);
static void dtrack_trace_cb(char *buf, uint32_t dst, int tool,
		int nprobes, void *vt);
static void dtrack_probe_remap_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack, char *triggertime);

static void dtrack_store_remap_probe(const struct dtrack *dt,
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t hop_resp, int status, const char *timestr);

static void dtrack_store_path(const struct dtrack *dt, const struct path *np,
		const char *timestr, const char *type, int nprobes);

static void dtrack_store_probe(const struct dtrack *dt,
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, int status, const char *timestr,
		uint64_t id);


static void dtrack_budget_remap_start(struct dtrack *dt, struct probereq *req);
static void dtrack_budget_remap_end(struct dtrack *dt, struct probereq *req,
		int nprobes);

double dtrack_percentage_paths_asn(struct dtrack *dt, int asn);
int dtrack_check_duplicate_event(struct dtrack *dt, struct event *ev);
void dtrack_update_remap_events(struct dtrack *dt, uint32_t dst);
void dtrack_update_ipath_events_change(struct dtrack *dt, uint32_t dst,\
		struct path_lczs *pl, char *remap_enq_stamp);
void dtrack_update_ipath_events_nochange(struct dtrack *dt, uint32_t dst,\
		char *remap_enq_stamp);
static char * dtrack_ident_str(void);

static void dtrack_detect_routing_event(struct path *oldpath, /* {{{ */
		struct path *newpath, uint32_t dst, struct dtrack *dt,
		struct probereq *req);

static struct event* dtrack_build_routing_event(struct path *oldpath,
		uint32_t dst, struct path_lczs *pl, int lcz_id, struct dtrack *dt,
		char *timestr);

static int dtrack_probe_routing_event(struct dtrack *dt);

int dtrack_get_asn_from_ip(char *ip, int port);
int dtrack_get_hop_asn(struct pathhop *hop, struct dtrack *dt);
int dtrack_dtrack_get_path_first_asn(struct path *path, struct dtrack *dt);
int dtrack_check_asn_in_path(struct path *path, int target_asn, 
		struct dtrack *dt);
double dtrack_percentage_paths_asn(struct dtrack *dt, int asn);
struct eventreq* dtrack_eventreq_create(struct path *old, struct path *new,
	uint32_t dst, char *timestr);
void dtrack_eventreq_destroy(struct eventreq *evr);
// static void * dtrack_events_thread(void * vtrack);


static uint32_t* uint32dup(uint32_t uint32);
void dtrack_log_line(const char *func, int line, char* text);

static void dtrack_print_lcz(struct path *oldpath, struct path *newpath, 
		struct path_lczs *pl, uint32_t dst, int lcz_id, uint64_t id,
		struct dtrack *dt);


/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct dtrack * dtrack_create(struct opts *opts) /* {{{ */
{
	struct dtrack *dt = malloc(sizeof(struct dtrack));
	if(!dt) logea(__FILE__, __LINE__, NULL);

	dt->dstlist = malloc(opts->dstcnt * sizeof(uint32_t));
	if(!dt->dstlist) logea(__FILE__, __LINE__, NULL);
	memcpy(dt->dstlist, opts->dstlist, opts->dstcnt*sizeof(uint32_t));
	dt->dstcnt = opts->dstcnt;
	dt->budget = opts->probing_budget;
	dt->budgetfull = opts->probing_budget;
	dt->budgetctrl = opts->budget_control;
	dt->budgetfix = 0;
	dt->probing_algorithm = opts->probing_algorithm;
	dt->initial_ttl = opts->initial_ttl;
	dt->minperiod = opts->min_probe_period;
	dt->maxperiod = opts->max_probe_period;
	dt->ip2asn_port = opts->ip2asn_port;
	clock_gettime(CLOCK_REALTIME, &dt->tstamp);
	dt->tools = opts->remap_tools;
	logd(LOG_INFO, "%s tools=%d\n", __func__, opts->remap_tools);
	dt->flags = 0;
	dt->routing_event_module = opts->routing_event_module;
	if(opts->skip_tracking) dt->flags |= DTRACK_FLAG_STOP;

	if(opts->homogeneous_rates) {
		dt->flags |= DTRACK_FLAG_HOMOGENEOUS_RATES;
		logd(LOG_WARN, "%s: using homogeneous rates\n", __func__);
	}

	/* Retrace/Probe identifier */
	dt->retrace_all = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_all) goto out_retrace_all;
	dt->retrace_fifo = dlist_create();
	dt->retrace_fifo_events = dlist_create();
	dt->events_fifo = dlist_create();
	if(!dt->retrace_fifo || !dt->retrace_fifo_events || !dt->events_fifo) 
		goto out_retrace_fifo;
	dt->retrace_curr = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->retrace_curr) goto out_retrace_curr;
	dt->pending_probes = 0;

	dt->iface2info = map_create(iface_cmp_ip_ttl_data, NULL, NULL);
	dt->iface2infoev = map_create(iface_cmp_ip_data, NULL, NULL);
	if(!dt->iface2info || !dt->iface2infoev) goto out_retrace_curr;
	dt->dst2path = map_create(map_cmp_uint32, NULL, NULL);
	if(!dt->dst2path) goto out_iface2info;
	dt->pathdb = pathdb_create(opts->num_path_aliases);
	if(!dt->pathdb) goto out_dst2path;

	dt->alloc = alloc_create(opts, dt->tstamp, dt);
	if(!dt->alloc) goto out_pathdb;
	dt->prober = prober_create(opts, dtrack_probe_cb, dtrack_trace_cb, dt);
	if(!dt->prober) goto out_alloc;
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

	/* Routing events */
	dt->routing_event_curr = NULL;
	dt->next_routing_event_id = 1;
	dt->routing_event_waiting = dlist_create();
	if(!dt->routing_event_waiting) goto out_routing_event_w;
	dt->routing_event_remapping = dlist_create();
	if(!dt->routing_event_remapping) goto out_routing_event_r;

	dt->eventsfd = NULL;
	dt->difffd = NULL;
	if(opts->output_dir && opts->routing_event_module) {
		char *pfx = malloc(strlen(opts->output_dir) + 20);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/routing_events", opts->output_dir);
		dt->eventsfd = cyc_init_periodic(pfx, opts->output_rates_period);
		if(!dt->eventsfd) logea(__FILE__, __LINE__, NULL);
		free(pfx);

		pfx = malloc(strlen(opts->output_dir) + 20);
		if(!pfx) logea(__FILE__, __LINE__, NULL);
		sprintf(pfx, "%s/path_diff", opts->output_dir);
		dt->difffd = cyc_init_periodic(pfx, opts->output_rates_period);
		if(!dt->difffd) logea(__FILE__, __LINE__, NULL);	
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

	timespec_fromdouble(0.0, &dt->realloc_tstamp);
	timespec_fromdouble(opts->realloc_period, &dt->realloc_period);
	dt->initial_rates_updated = 0;
	{
		int i;
		struct timespec ten_seconds = {10, 0};
		for(i = 0; i < dt->dstcnt; i++) {
			char *tstr = dtrack_ident_str();
			dtrack_retrace_enqueue(dt, dt->tools, dt->dstlist[i], 0, tstr);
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
	if(pthread_create(&dt->thread, NULL, dtrack_thread, dt)) goto out_mutex;
	// if(pthread_create(&dt->thread_events, NULL, dtrack_events_thread, dt)) goto out_mutex;

	srand(time(NULL)); // For events

	return dt;

	out_mutex:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	pthread_mutex_destroy(&dt->mutex);
	out_newpath:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	if(dt->newpath_post) free(dt->newpath_post);
	rmpcost_destroy(dt->rmpcost);
	out_routing_event_r:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	dlist_destroy(dt->routing_event_waiting, NULL);
	out_routing_event_w:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	dlist_destroy(dt->routing_event_remapping, NULL);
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
	map_destroy(dt->iface2infoev, NULL);
	out_retrace_curr:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	map_destroy(dt->retrace_curr, NULL);
	out_retrace_fifo:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	dlist_destroy(dt->retrace_fifo, NULL);
	dlist_destroy(dt->retrace_fifo_events, NULL);
	dlist_destroy(dt->events_fifo, NULL);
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
	logd(LOG_INFO, "%s: alloc_destroy\n",	__func__);
	pthread_mutex_unlock(&dt->mutex);
	alloc_destroy(dt->alloc);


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
	pathdb_destroy(dt->pathdb);
	map_destroy(dt->dst2path, dtrack_dst2path_free);
	map_destroy(dt->iface2info, dtrack_iface2info_free);
	map_destroy(dt->iface2infoev, dtrack_iface2info_free);
	map_destroy(dt->retrace_curr, prober_request_destroy_map);
	dlist_destroy(dt->retrace_fifo, free);
	dlist_destroy(dt->retrace_fifo_events, free);
	dlist_destroy(dt->events_fifo, free);
	map_destroy(dt->retrace_all, prober_request_destroy_map);
	free(dt->dstlist);
	dlist_destroy(dt->routing_event_remapping, event_destroy);
	dlist_destroy(dt->routing_event_waiting, event_destroy);
	if(dt->routing_event_curr) event_destroy(dt->routing_event_curr);
	free(dt);
} /* }}} */

/*****************************************************************************
 * static implementations
 ****************************************************************************/

static void * dtrack_thread(void * vtrack) /* {{{ */
{
	char *timestr;
	struct dtrack *dt = (struct dtrack *)vtrack;
	if(pthread_mutex_lock(&dt->mutex)) goto out;
	while(!(dt->flags & DTRACK_FLAG_STOP)) {

		dtrack_log_line(__func__, __LINE__, "init thread!");
		/* dtrack_probe_routing_event returns 1 when it sends
			a probe to an event and 0 when:
			(1) There is no active routing event, i.e.,
				dt->routing_event_curr == NULL
			(2) The event is waiting for available groups, i.e.,
				all groups are waiting for a reply
			(3) The routing event ended but it is waiting for
				the remaining probes to return */
		// if(dtrack_probe_routing_event(dt)){
		// 	dtrack_log_line(__func__, __LINE__, "verification");
		// 	logd(LOG_INFO, "%s: event_list (%d)\n", __func__, dlist_size(dt->routing_event_waiting));
		// 	dtrack_sleep(dt);
		// 	continue;
		// }
		logd(LOG_INFO, "%s: event_list (%d)\n", __func__, dlist_size(dt->routing_event_waiting));
		int event_probed = 0;
		while(dlist_size(dt->routing_event_waiting) || dt->routing_event_curr){
			if(!dtrack_probe_routing_event(dt)){
				pthread_mutex_unlock(&dt->mutex);
				pthread_mutex_lock(&dt->mutex);
			}
			event_probed = 1;
		}
		assert(dlist_size(dt->routing_event_waiting) == 0 && !dt->routing_event_curr);
		if(event_probed){
			dtrack_sleep(dt);
			continue;
		}
	
		dtrack_log_line(__func__, __LINE__, "detection probe");
		/* When dtrack_probe_routing_event returns 0, we send
			a dtrack probe to find change. First, we select a
			dst to probe.*/
		uint32_t dst = seq_pop(dt->seq);

		/* If all destinations are in retrace_all, there is no
			dst to probe, so we call dtrack_sleep! */
		if(map_count(dt->retrace_all) == dt->dstcnt) {
			//logd(LOG_INFO, "%s: all destinations queued\n",	__func__);
			dtrack_log_line(__func__, __LINE__, "all queued");
			dtrack_sleep(dt);
			continue;
		}

		/* If dst in retrace_all, we skip the destination and try to
			probe a routing event*/
		if(map_find(dt->retrace_all, &dst, NULL)){
			dtrack_log_line(__func__, __LINE__, "in queue");
			dtrack_sleep(dt);
			continue;
		}

		if(dlist_size(dt->routing_event_waiting) || dt->routing_event_curr)
			continue;
			
		/* If dst is not in retrace_all, we probe it. */
		dtrack_log_line(__func__, __LINE__, "detection");
		dtrack_probe_dst(dt, dst);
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

int dtrack_probe_routing_event(struct dtrack *dt){

	/* Verifies if the current event finished */
	if(dt->routing_event_curr && event_is_verified(dt->routing_event_curr)){
		logd(LOG_INFO, "%s: routing event (id=%"PRIu64") finished\n",	__func__,
			event_id(dt->routing_event_curr));
		if(event_is_pending_remap(dt->routing_event_curr)){
			event_log_pending_remap(dt->routing_event_curr);
			dlist_push_right(dt->routing_event_remapping,
				dt->routing_event_curr);
		} else {
			event_log_end(dt->routing_event_curr);
			event_destroy(dt->routing_event_curr);
		}
		dt->routing_event_curr = NULL;
	}

	if(!dt->routing_event_curr) {
		dt->routing_event_curr = dlist_pop_left(dt->routing_event_waiting);
		if(!dt->routing_event_curr) assert(dlist_size(dt->routing_event_waiting) == 0);
		return 0;
	}

	uint32_t dst;
	uint8_t idx, flowid;
	event_pop_ipath_info(dt->routing_event_curr, &dst, &idx, &flowid);

	if(dst == UINT32_MAX) return 0;

	dt->pending_probes++;

	char *timestr = dtrack_ident_str();
	prober_probe(dt->prober, dst, idx + dt->initial_ttl,
			flowid, timestr, event_id(dt->routing_event_curr));
	free(timestr);

	return 1;
}

static void dtrack_probe_dst(struct dtrack *dt, uint32_t dst) /* {{{ */
{
	dtrack_log_line(__func__, __LINE__, "begin");
	
	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) logea(__FILE__, __LINE__, "probing untracked destination");

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';
	logd(LOG_EXTRA, "%s: %s\n", __func__, addr);

	struct iface *iffmin = NULL;
	struct ifinfo *iiffmin = NULL;
	int target_ttl;
	int target_flowid;

	if(dt->probing_algorithm == 0){ /* per-link */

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
		if(!iffmin) goto out_tooshort_detection;
		target_ttl = iface_ttl(iffmin);
		if(target_ttl+1 >= MAX_PATH_LENGTH) goto out_toolong_detection;
		target_flowid = iface_random_flowid(iffmin);
	}

	if(dt->probing_algorithm == 1){ /* per-hop */

		target_ttl = path_next_ttl(p, MAX_PATH_LENGTH);
		struct pathhop *hop = path_get_pathhop(p, target_ttl);
		if(!hop) {
			target_flowid = DEFAULT_FLOWID;
		} else {
			iffmin = pathhop_iffmin(hop);
        	target_flowid = iface_random_flowid(iffmin);
			assert(target_ttl == iface_ttl(iffmin));
		}	
	}

	dt->pending_probes++;

	char *timestr = dtrack_ident_str();
	prober_probe(dt->prober, dst, target_ttl + dt->initial_ttl,
			target_flowid, timestr, NO_ROUTING_EVENT);
	free(timestr);

	if(dt->probing_algorithm == 0 && iiffmin) iiffmin->tstamp = dt->tstamp;
	if(dt->probing_algorithm == 1 && iffmin) iface_update_tstamp(iffmin, dt->tstamp);

	dtrack_log_line(__func__, __LINE__, "end");
	return;

	out_toolong_detection:
	logd(LOG_EXTRA, "%s: path too long\n", __func__);
	return;
	out_tooshort_detection:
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
		dtrack_log_line(__func__, __LINE__, "sleeping");
		nanosleep(&aux, NULL);
		dtrack_log_line(__func__, __LINE__, "waking");
		pthread_mutex_lock(&dt->mutex);
		// Interrupt budgetctl if there is a new event
		if(dlist_size(dt->routing_event_waiting)) break;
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
	dtrack_log_line(__func__, __LINE__, "sleeping");
	nanosleep(&aux, NULL);
	dtrack_log_line(__func__, __LINE__, "waking");
	pthread_mutex_lock(&dt->mutex);
} /* }}} */

static void dtrack_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid, /*{{{*/
		uint32_t answer_ip, void *vtrack, char *triggertime, uint64_t id)
{
	struct dtrack *dt = (struct dtrack *)vtrack;
	ttl -= dt->initial_ttl; /* arrays start counting from zero, routers at 1 */

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(dst), dst_str, INET_ADDRSTRLEN);

	dtrack_log_line(__func__, __LINE__, "locking");
	pthread_mutex_lock(&dt->mutex);
	dtrack_log_line(__func__, __LINE__, "locked");

	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) goto out_nopath;

	struct timespec ptime = path_tstamp(p);
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	double time_since_last_remap = timespec_sub_double(now, ptime);	

	if(time_since_last_remap < MIN_SEC_BETWEEN_REMAPS){
		logd(LOG_INFO, "%s: dst %s was remapped %lf seconds ago!\n", __func__, 
			dst_str, time_since_last_remap);
	}

	int changed;
	if(id == NO_ROUTING_EVENT){
		changed = path_check_change(p, ttl, flowid, answer_ip);
	} else {
		uint32_t ip = event_get_ip_from_ipath(dt->routing_event_curr, dst, ttl);
		changed = (ip != answer_ip);
		if(changed){
			char *ipstr = strdup(inet_ntoa(*(struct in_addr *)&ip));
			char *answer_ipstr = strdup(inet_ntoa(*(struct in_addr *)&answer_ip));
			logd(LOG_INFO, "%s: routing event %d: %s (%d) changed from %s to %s, %d %u %u\n",
				__func__, event_id(dt->routing_event_curr), dst_str, ttl,
				ipstr, answer_ipstr, changed, ip, answer_ip);
			free(ipstr);
			free(answer_ipstr);
		}
	}
	int status = changed ? DTRACK_PROBE_STATUS_CHANGE :
			DTRACK_PROBE_STATUS_MATCH;

	dtrack_store_probe(dt, p, ttl + dt->initial_ttl, flowid, answer_ip,
			status, triggertime, id);
	dt->pending_probes--;

	/* Uses the probe result to update all waiting events. */
	// dtrack_update_ipath_events_probe(dt, dst, status, ttl, triggertime);

	/* It is not a verification probe but a detection probe. */
	if(id == NO_ROUTING_EVENT){
		// Detection probes that find changes must wait a minimum time before remap the
		// same destination.
		if(time_since_last_remap >= MIN_SEC_BETWEEN_REMAPS && status == DTRACK_PROBE_STATUS_CHANGE){
			char *timestr = dtrack_ident_str();
			dtrack_retrace_enqueue(dt, dt->tools, dst, ttl + dt->initial_ttl, timestr);
			free(timestr);
		}
		pthread_mutex_unlock(&dt->mutex);
		dtrack_log_line(__func__, __LINE__, "unlocking no_event");
		return;
	}

	/* Routing events are sequential, thus all probes must return
		before DTrack go to the next routing event.	*/
	assert(id == event_id(dt->routing_event_curr));
	event_update(dt->routing_event_curr, dst, status);

	/* Verification probe did not find any changes. */
	if(status == DTRACK_PROBE_STATUS_MATCH) {
		pthread_mutex_unlock(&dt->mutex);
		dtrack_log_line(__func__, __LINE__, "unlocking no_change");
		return;
	}

	// Log if verification probe discovered a change that dtrack missed!
	if(!map_find(dt->retrace_all, &dst, NULL) && id != NO_ROUTING_EVENT){
		logd(LOG_INFO, "%s: newpath found for: %s (%d)\n", __func__, dst_str,
			map_count(dt->retrace_all));
		event_newpath(dt->routing_event_curr, dst);
	}
	
	/* As detection probes that found change, verification probes also 
		need to wait a minimum time before remap the same destination. */
	if(!(time_since_last_remap >= MIN_SEC_BETWEEN_REMAPS)){
		pthread_mutex_unlock(&dt->mutex);
		dtrack_log_line(__func__, __LINE__, "unlocking change no_remap");
		return;
	}


	if(!path_check_change(p, ttl, flowid, answer_ip)){
		pthread_mutex_unlock(&dt->mutex);
		dtrack_log_line(__func__, __LINE__, "path already updated");
		return;	
	}
		
	dtrack_log_line(__func__, __LINE__, "path enqueue");
	char *timestr = dtrack_ident_str();
	dtrack_retrace_enqueue(dt, dt->tools, dst, ttl + dt->initial_ttl, timestr);
	free(timestr);
	
	/* Priorize remappings from routing events */
	struct probereq *req = map_find(dt->retrace_all, &dst, NULL);
	assert(req);
	event_add_remap(dt->routing_event_curr, req->dst);

	if(!map_find(dt->retrace_curr, &dst, NULL)){
		req = dlist_find_remove(dt->retrace_fifo, req,
				prober_request_cmp_dst, NULL);
		assert(req && status == DTRACK_PROBE_STATUS_CHANGE);
		req->routing_event_id = id;
		dlist_push_right(dt->retrace_fifo_events, req);
	}

	dtrack_log_line(__func__, __LINE__, "unlocking change");
	pthread_mutex_unlock(&dt->mutex);
	return;

	char addr[INET_ADDRSTRLEN] = "0.0.0.0";
	out_nopath:
	inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN);
	logd(LOG_DEBUG, "%s: probe to untracked dst %s\n", __func__, addr);
	pthread_mutex_unlock(&dt->mutex);
	return;
} /* }}} */

static void dtrack_trace_cb(char *buf, uint32_t dst, int tool,/*{{{*/
		int nprobes, void *vt)
{
	struct dtrack *dt = (struct dtrack *)vt;

	assert(buf);
	struct path *newpath = path_create_str_safe(buf, dst);
	assert(newpath && dst == path_dst(newpath));
	free(buf);

	dtrack_log_line(__func__, __LINE__, "locking");
	pthread_mutex_lock(&dt->mutex);
	dtrack_log_line(__func__, __LINE__, "locked");

	struct probereq *req = map_find(dt->retrace_curr, &dst, NULL);
	assert(req && (tool & req->request) && (tool & req->pending));

	if(tool == PROBER_REMAP_REMAPRT) {
		dtrack_store_path(dt, newpath, req->timestr, "remaprt", nprobes);
	} else if(tool == PROBER_REMAP_SCAMPER) {
		dtrack_store_path(dt, newpath, req->timestr, "scamper", nprobes);
	} else if(tool == PROBER_REMAP_FAST_MDA) {
		dtrack_store_path(dt, newpath, req->timestr, "fastmda", nprobes);
	}
	req->pending &= ~tool;

	if((req->request == PROBER_REMAP_SCAMPER) &&
			(tool != PROBER_REMAP_SCAMPER)) goto out;
	if((req->request == PROBER_REMAP_FAST_MDA) &&
			(tool != PROBER_REMAP_FAST_MDA)) goto out;

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(req->dst), dst_str, INET_ADDRSTRLEN);

	struct path *oldpath = map_delete(dt->dst2path, &dst);

	assert(oldpath || tool != 0); /* first run */

	if(oldpath) dtrack_iface_delete_ev(dt, oldpath);
	// Detect routing event only if the remapping is not from a routing event
	// if((dt->routing_event_module) && (oldpath) && !req->routing_event_id){
	if((dt->routing_event_module) && (oldpath)){
		struct path *oldpath_copy = path_create_copy(oldpath);
		struct path *newpath_copy = path_create_copy(newpath);
		dtrack_detect_routing_event(oldpath_copy, newpath_copy, dst, dt, req);
		path_destroy(oldpath_copy);
		path_destroy(newpath_copy);
	}

	if(oldpath) {
		dtrack_iface_delete(dt, oldpath);
		path_destroy(oldpath);
	}

	map_assert_insert(dt->dst2path, path_dstptr(newpath), newpath);
	dtrack_iface_add_ev(dt, newpath);
	dtrack_iface_add(dt, newpath);
	pathdb_alias(dt->pathdb, newpath);
	logd(LOG_EXTRA, "%s: alias %d of %d\n", __func__, path_alias(newpath),
			pathdb_naliases(dt->pathdb, path_dst(newpath)));

	alloc_update_path(dt->alloc, dt->tstamp, newpath);
	dtrack_check_update_rates(dt);
	dtrack_budget_remap_end(dt, req, nprobes);

	dtrack_retrace_next(dt);

	out:
	if(!req->pending) {
		map_assert_delete(dt->retrace_curr, &dst);
		map_assert_delete(dt->retrace_all, &dst);
		prober_request_destroy(req);
	}
	dtrack_update_remap_events(dt, dst);
	logd(LOG_INFO, "%s: unlocking\n", __func__);
	pthread_mutex_unlock(&dt->mutex);
	return;
} /* }}} */


void dtrack_print_lcz(struct path *oldpath, struct path *newpath, 
		struct path_lczs *pl, uint32_t dst, int lcz_id, uint64_t id,
		struct dtrack *dt){

	int *lcz_hops_old = path_lczs_hops_old(pl, lcz_id);
	int *lcz_hops_new = path_lczs_hops_new(pl, lcz_id);
	int lcz_len_old = path_lczs_len_old(pl, lcz_id);
	int lcz_len_new = path_lczs_len_new(pl, lcz_id);
	
	char outstr_old[MAX_CHAR_LOG_LINE];
	char outstr_new[MAX_CHAR_LOG_LINE];
	char tempstr[MAX_CHAR_LOG_LINE];
	char *hopstr;

	for(int i = 0; i < lcz_len_old; i++){
		int lcz_ttl = lcz_hops_old[i];
		struct pathhop *hop = path_get_pathhop(oldpath, lcz_ttl);
		if(hop) hopstr = pathhop_tostr_short(hop);
		else hopstr = strdup("255.255.255.255");
		if(i==0)
			sprintf(outstr_old, "%s", hopstr);
		else {
			sprintf(tempstr, "%s|%s", outstr_old, hopstr);
			sprintf(outstr_old, "%s", tempstr);
		}
		free(hopstr);
	}

	for(int i = 0; i < lcz_len_new; i++){
		int lcz_ttl = lcz_hops_new[i];
		struct pathhop *hop = path_get_pathhop(newpath, lcz_ttl);
		if(hop) hopstr = pathhop_tostr_short(hop);
		else hopstr = strdup("255.255.255.255");
		if(i==0)
			sprintf(outstr_new, "%s", hopstr);
		else {
			sprintf(tempstr, "%s|%s", outstr_new, hopstr);
			sprintf(outstr_new, "%s", tempstr);
		}
		free(hopstr);
	}

	char outstr[MAX_CHAR_LOG_LINE];

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);
	sprintf(outstr, "%"PRIu64" %s %s %s", id, dst_str, 
			outstr_old, outstr_new);

	if(dt->difffd) {
		if(!cyc_printf(dt->difffd, "%s\n", outstr)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
}

static void dtrack_detect_routing_event(struct path *oldpath, /* {{{ */
		struct path *newpath, uint32_t dst, struct dtrack *dt,
		struct probereq *req)
{
	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

	struct path_lczs *pl = path_diff(oldpath, newpath, flags);
	if(!pl){
		logd(LOG_INFO,"%s: Memory error allocating lcz %s\n", __func__, dst_str);
		return;
	}

	int num_lczs = path_lczs_num(pl);
	// No changes found (This should not happen according to DTrack paper)
	if(num_lczs == 0) {
		path_lczs_destroy(pl);
		//dtrack_update_ipath_events_nochange(dt, dst, req->timestr);
		return;
	}

	// Update dst status in each event
	dtrack_update_ipath_events_change(dt, dst, pl, req->timestr);

	// Process each Local Change Zone (LCZ)
	dtrack_iface_add_ev(dt, oldpath);
	for(int i=0; i < num_lczs; i++){
		// Only build an event if the remapping is not from another event
		struct event *ev = NULL;
		if(!req->routing_event_id){
			ev = dtrack_build_routing_event(oldpath, dst, pl, i,
				dt, req->timestr);
			if(ev) dlist_push_right(dt->routing_event_waiting, ev);
		}

		// Print data to debug
		if(ev){
			dtrack_print_lcz(oldpath, newpath, pl, dst, i, ev->id, dt);
		} else {
			dtrack_print_lcz(oldpath, newpath, pl, dst, i, req->routing_event_id, dt);
		}
	}

	dtrack_iface_delete_ev(dt, oldpath);
	path_lczs_destroy(pl);
} /* }}} */


struct event* dtrack_build_routing_event(struct path *lcz_path, uint32_t dst,
		struct path_lczs *pl, int lcz_id, struct dtrack *dt, char *timestr_ev){

	int *lcz_hops_old = path_lczs_hops_old(pl, lcz_id);
	int lcz_len_old = path_lczs_len_old(pl, lcz_id);
	int lcz_len_new = path_lczs_len_new(pl, lcz_id);

	// Ignore event if branch hop is intersected by many paths (close to origin)
	struct pathhop *branch_hop = path_get_pathhop(lcz_path, lcz_hops_old[0]);
	
	// It may happen if source does not respond.
	if(pathhop_star(branch_hop)) return NULL;

	for(int j = 0; j < pathhop_nifaces(branch_hop); j++) {
		struct iface *iface = pathhop_get_iface(branch_hop,j);
		struct ifinfoev *info = map_find(dt->iface2infoev, iface, NULL);
		double frac_paths = info->refs/(double)dt->dstcnt;
		if(frac_paths > 0.8) {
			dtrack_log_line(__func__, __LINE__, "event at origin");
			return NULL;
		}
	}

	struct event *ev = event_create(lcz_path, dst, lcz_hops_old, lcz_len_old,
		dt->next_routing_event_id, timestr_ev, dt->eventsfd);
	if(!ev) return NULL;
	if(dtrack_check_duplicate_event(dt, ev)){
		event_log_repeated(ev);
		event_destroy(ev);
		return NULL;
	}

	char ipath_dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	char ev_dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	char intersect_ip_str[INET_ADDRSTRLEN] = "0.0.0.0";

	inet_ntop(AF_INET, &dst, ev_dst_str, INET_ADDRSTRLEN);
	
	dtrack_log_line(__func__, __LINE__, "parsing LCZ");
	// Parses each hop of the LCZ
	for(int i = 1; i < lcz_len_old; i++){ // i=1 skips branch

		// Skips join if the size of LCZ did not change
		if(lcz_len_new == lcz_len_old && i == lcz_len_old-1)
			continue;
		
		int lcz_ttl = lcz_hops_old[i];
		struct pathhop *hop = path_get_pathhop(lcz_path, lcz_ttl);
		if(!hop) {
			assert(path_length(lcz_path) == lcz_ttl);
			continue;			
		}
		if(pathhop_star(hop)) continue;
		
		// Parses each iface of the hop
		for(int j = 0; j < pathhop_nifaces(hop); j++) {
			struct iface *iface_lcz = pathhop_get_iface(hop, j);
			assert(iface_lcz);
			struct ifinfoev *info = map_find(dt->iface2infoev, iface_lcz, NULL);
			assert(info);
			uint32_t ip = iface_ip(iface_lcz);

			// Process each path that intersects the iface
			struct pavl_map_trav trav;
			struct path *ipath = map_t_first(&trav, info->dst2path, NULL);
			for(; ipath; ipath = map_t_next(&trav, NULL)) {
				struct iface *iface_ipath = iface_from_ip(ipath, ip);
				assert(iface_ipath);	
				uint8_t candidate_flowid = iface_random_flowid(iface_ipath);
				uint8_t candidate_ttl = iface_ttl(iface_ipath);
				uint32_t ipath_dst = path_dst(ipath);
				
				if(ipath_dst == dst) continue;

				inet_ntop(AF_INET, &ipath_dst, ipath_dst_str, INET_ADDRSTRLEN);
				inet_ntop(AF_INET, &ip, intersect_ip_str, INET_ADDRSTRLEN);
				logd(LOG_INFO, "%s: ev_dst=%s ev_idx=%d ipath_dst=%s ipath_idx=%d intersecting_ip=%s\n",
					__func__, ev_dst_str, lcz_ttl, ipath_dst_str, candidate_ttl, intersect_ip_str);
				ev_add_ipath_info(ev, ipath_dst, candidate_ttl, candidate_flowid,
					lcz_ttl, ip);				
			}
		}
	}
	event_create_groups(ev);
	if(event_num_groups(ev) == 0){
		dtrack_log_line(__func__, __LINE__, "event with 0 groups");
		event_destroy(ev);
		return NULL;
	}
	dtrack_log_line(__func__, __LINE__, "valid event");
	dt->next_routing_event_id++;
	event_log_init(ev);
	return ev;
}

double dtrack_percentage_paths_asn(struct dtrack *dt, int asn){
	int paths_asn = 0;
	for(int j = 0; j < dt->dstcnt; j++) {
		struct path *p = map_find(dt->dst2path, &dt->dstlist[j], NULL);
		if(!p) continue;
		if(dtrack_check_asn_in_path(p, asn, dt)) paths_asn++;
	}
	float percentage_paths_asn = paths_asn/((float)dt->dstcnt);
	logd(LOG_INFO,"%s: asn=%d percentage=%.2f\n", __func__, 
		asn, percentage_paths_asn);
	return percentage_paths_asn;
}

int dtrack_check_duplicate_event(struct dtrack *dt, struct event *ev){
	int num_events = dlist_size(dt->routing_event_waiting);
	for(int i=0; i < num_events; i++){
		struct event *evt = dlist_get_index(dt->routing_event_waiting, i);
		logd(LOG_INFO,"%s: comparing ev=%" PRIu64" and evt=%" PRIu64"\n", 
			__func__, ev->id, evt->id);
		if(event_is_equal(evt, ev)){
			return 1;
		}
	}
	return 0;
}

void dtrack_update_ipath_events_nochange(struct dtrack *dt, uint32_t dst,
		char *remap_enq_stamp){

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);

	logd(LOG_INFO,"%s: %s\n", __func__, dst_str);

	int remap_enq_time = atoi(remap_enq_stamp);

	int num_events = dlist_size(dt->routing_event_waiting);
	for(int i=0; i < num_events; i++){

		struct event *ev = dlist_get_index(dt->routing_event_waiting, i);
		
		// int ev_enq_time = atoi(ev->path_enq_time);
		// if(ev_enq_time >= remap_enq_time){
		// 	logd(LOG_INFO,"%s: ipath %s skipped eventid=%"PRIu64"\n", 
		// 		__func__, dst_str, event_id(ev));
		// 	continue;
		// } 
		
		if(!event_has_dst(ev, dst)) continue;
		
		int ipath_verified = event_set_ipath_verified(ev, dst);
		if(!ipath_verified) continue; // Already verified
		logd(LOG_INFO,"%s: ipath %s set no_change eventid=%"PRIu64"\n", 
			__func__, dst_str, event_id(ev));
		event_update(ev, dst, DTRACK_PROBE_STATUS_MATCH);
	}
}

void dtrack_update_ipath_events_change(struct dtrack *dt, uint32_t dst,\
		struct path_lczs *pl, char *remap_enq_stamp){

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);

	logd(LOG_INFO,"%s: %s\n", __func__, dst_str);

	int remap_enq_time = atoi(remap_enq_stamp);

	int num_lczs = path_lczs_num(pl);
	int num_events = dlist_size(dt->routing_event_waiting);
	for(int i=0; i < num_events; i++){
		struct event *ev = dlist_get_index(dt->routing_event_waiting, i);
		
		//int ev_enq_time = atoi(ev->path_enq_time);
		//if(ev_enq_time >= remap_enq_time){
		//	logd(LOG_INFO,"%s: ipath %s skipped eventid=%"PRIu64"\n", 
		//		__func__, dst_str, event_id(ev));
		//	continue;
		//} 
		
		if(!event_has_dst(ev, dst)) continue;
		
		int ipath_verified = event_set_ipath_verified(ev, dst);
		if(!ipath_verified) continue; // Already verified

		int dst_status = DST_NOT_INTERSECT;
		for(int j=1; j < num_lczs; j++){
			int *lcz_hops_old = path_lczs_hops_old(pl, j);
			int lcz_len_old = path_lczs_len_old(pl, j);
			int lcz_len_new = path_lczs_len_new(pl, j);

			/* if the size of LCZ changes, any probe from branch will detect
			  the change (FALSE) */
			if(lcz_len_new != lcz_len_old){
				int branch = lcz_hops_old[0];
				for(int k=branch; k < MAX_PATH_LENGTH; k++){
					int dst_status = event_check_dst(ev, dst, k);
					if(dst_status == DST_INTERSECT){
						logd(LOG_INFO,"%s: ipath %s set change size_diff eventid=%"PRIu64" ttl=%d\n", 
							__func__, dst_str, event_id(ev), k);
						event_update(ev, dst, DTRACK_PROBE_STATUS_CHANGE);
						break;
					}
				}
				if(dst_status == DST_INTERSECT) break;
			} else {
				// Check if the ipath has hops in common with the LCZ
				for(int k=1; k < lcz_len_old; k++){ // skip branch
					int lcz_ttl = lcz_hops_old[k];
					int dst_status = event_check_dst(ev, dst, lcz_ttl);
					if(dst_status == DST_INTERSECT){
						logd(LOG_INFO,"%s: ipath %s set change size_equal eventid=%"PRIu64" ttl=%d\n", 
							__func__, dst_str, event_id(ev), lcz_ttl);
						event_update(ev, dst, DTRACK_PROBE_STATUS_CHANGE);
						break;
					}
				}
				if(dst_status == DST_INTERSECT) break;
			}
		}

		if(dst_status == DST_NOT_INTERSECT){
			logd(LOG_INFO,"%s: ipath %s set no_change eventid=%"PRIu64"\n", 
				__func__, dst_str, event_id(ev));
			event_update(ev, dst, DTRACK_PROBE_STATUS_MATCH);
		}
	}
}


void dtrack_update_ipath_events_probe(struct dtrack *dt, uint32_t dst,
		int status, int ttl, char *probe_enq_stamp){

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dst_str, INET_ADDRSTRLEN);

	logd(LOG_INFO,"%s: %s\n", __func__, dst_str);

	int probe_enq_time = atoi(probe_enq_stamp);

	int num_events = dlist_size(dt->routing_event_waiting);
	for(int i=0; i < num_events; i++){

		struct event *ev = dlist_get_index(dt->routing_event_waiting, i);
		
		int ev_enq_time = atoi(ev->path_enq_time);
		if(ev_enq_time >= probe_enq_time){
			logd(LOG_INFO,"%s: ipath %s skipped eventid=%"PRIu64"\n", 
				__func__, dst_str, event_id(ev));
			continue;
		} 
		
		if(!event_has_dst(ev, dst)) continue;
		
		int dst_status = event_check_dst(ev, dst, ttl);
		if(dst_status == DST_NOT_INTERSECT) continue;

		int ipath_verified = event_set_ipath_verified(ev, dst);
		if(!ipath_verified) continue; // Already verified

		if(status == DTRACK_PROBE_STATUS_CHANGE){
			logd(LOG_INFO,"%s: ipath %s set change eventid=%"PRIu64"\n", 
				__func__, dst_str, event_id(ev));
			event_update(ev, dst, DTRACK_PROBE_STATUS_CHANGE);
		} else {
			logd(LOG_INFO,"%s: ipath %s set no_change eventid=%"PRIu64"\n", 
				__func__, dst_str, event_id(ev));
			event_update(ev, dst, DTRACK_PROBE_STATUS_MATCH);
		}
	}
}

void dtrack_update_remap_events(struct dtrack *dt, uint32_t dst){
	struct dlist *new_remapping_list = dlist_create();

	dtrack_log_line(__func__, __LINE__, "begin");

	int num_events = dlist_size(dt->routing_event_remapping);
	for(int i=0; i < num_events; i++){
		struct event *ev = dlist_get_index(dt->routing_event_remapping, i);
		event_delete_remap(ev, dst);
		if(event_is_pending_remap(ev)){
			dlist_push_right(new_remapping_list, ev);
			continue;
		};
		event_log_end(ev);
		event_destroy(ev);
	}
	dlist_destroy(dt->routing_event_remapping, NULL);
	dt->routing_event_remapping = new_remapping_list;
	if(dt->routing_event_curr)
		event_delete_remap(dt->routing_event_curr, dst);

	dtrack_log_line(__func__, __LINE__, "end");
}

static void dtrack_retrace_enqueue(struct dtrack *dt, int tools, /*{{{*/
		uint32_t dst, uint8_t ttl, const char *timestr)
{

	pthread_mutex_lock(&dt->mutex);

	if(map_find(dt->retrace_all, &dst, NULL)) goto out;

	struct path *p = map_find(dt->dst2path, &(dst), NULL);
	assert(p || tools != 0);

	struct probereq *req;
	char *hopstr = NULL;
	if(PROBER_REMAP_REMAPRT & tools) 
		hopstr = path_tohopstr(p);
	req = prober_request_create(tools, dst, ttl, timestr, hopstr);
	if(hopstr) free(hopstr);

	map_assert_insert(dt->retrace_all, &(req->dst), req);

	dlist_push_right(dt->retrace_fifo, req);
	dtrack_retrace_next(dt);

	out:
	pthread_mutex_unlock(&dt->mutex);
} /* }}} */

static void dtrack_retrace_next(struct dtrack *dt) /* {{{ */
{
	/* dt->mutex must be locked */
	struct probereq *req;
	if(map_count(dt->retrace_curr) >= DTRACK_SCAMPER_INSTANCES) return;
	if(!dlist_empty(dt->retrace_fifo_events)){
		req = dlist_pop_left(dt->retrace_fifo_events);
	} else {
		if(dlist_empty(dt->retrace_fifo)) return;
		req = dlist_pop_left(dt->retrace_fifo);
	}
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

	if((dt->flags & DTRACK_FLAG_HOMOGENEOUS_RATES) &&
			seq_gen(dt->seq) > 0) {
		logd(LOG_DEBUG, "%s: reusing homogeneous rates\n", __func__);
		return;
	}

	// Sends signal to alloc thread to update rates
	alloc_submit_update_request(dt->alloc);

} /* }}} */

static void dtrack_iface_add_ev(struct dtrack *dt, /* {{{ */
		struct path *p)
{
	struct pavl_traverser t;
	struct iface *i, *newif;

	// For per-link probing
	for(i = pavl_t_first(&t, path_interfaces(p)); i; i= pavl_t_next(&t)) {
		struct ifinfoev *info = map_find(dt->iface2infoev, i, NULL);
		if(!info) {
			newif = iface_create_copy(i);
			if(!newif) logea(__FILE__, __LINE__, NULL);
			info = malloc(sizeof(struct ifinfoev));
			if(!info) logea(__FILE__, __LINE__, NULL);
			info->dst2path = map_create(map_cmp_uint32, NULL, NULL);
			if(!info->dst2path) logea(__FILE__, __LINE__, NULL);
			info->refs = 0;
			map_assert_insert(dt->iface2infoev, newif, info);
		}
		info->refs++;
		map_assert_insert(info->dst2path, path_dstptr(p), p);
	}	
	return;
}

static void dtrack_iface_delete_ev(struct dtrack *dt, /* {{{ */
		struct path *p)
{
	struct pavl_traverser t;
	struct iface *i, *oldif;

	for(i = pavl_t_first(&t, path_interfaces(p)); i; i = pavl_t_next(&t)) {
		struct ifinfoev *info = map_find(dt->iface2infoev, i,
				(const void **)&oldif);
		assert(info);
		info->refs--;
		map_delete(info->dst2path, path_dstptr(p));
		if(info->refs == 0) {
			assert(map_count(info->dst2path) == 0);
			map_destroy(info->dst2path, NULL);
			map_assert_delete(dt->iface2infoev, oldif);
			iface_destroy(oldif);
			free(info);
		}
	}
	return;
}

static void dtrack_iface_add(struct dtrack *dt, /* {{{ */
		struct path *p)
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
		struct path *p)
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
			if(!cyc_printf(dt->pathfd, "%d %s %s %s %s\n",
				nprobes, timestr, timestr_store, tool, pstr))
				loge(LOG_DEBUG, __FILE__, __LINE__);
	}
	free(timestr_store);
	free(pstr);
} /* }}} */

static void dtrack_store_probe(const struct dtrack *dt, /* {{{ */
		const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t hop, int status, const char *timestr,
		uint64_t id)
{
	char *timestr_store = dtrack_ident_str();
	char daddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char haddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char line[4096];
	uint32_t dst = path_dst(p);
	inet_ntop(AF_INET, &dst, daddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &hop, haddr, INET_ADDRSTRLEN);
	snprintf(line, 4096, "change=%d t_enq=%s t_sto=%s dst=%s"
			" ttl=%d flow=%d resp=%s id=%" PRIu64,
			status, timestr, timestr_store, daddr, (int)ttl,
			(int)flowid, haddr, id);
	logd(LOG_INFO, "%s\n", line);
	if(dt->probefd) {
		if(!cyc_printf(dt->probefd, "%s\n", line)) {
			loge(LOG_DEBUG, __FILE__, __LINE__);
		}
	}
	free(timestr_store);
	return;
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

static uint32_t* uint32dup(uint32_t uint32) /* {{{ */
{
	uint32_t *uint32_ptr = (uint32_t*)malloc(sizeof(uint32_t));
	*uint32_ptr = uint32;
	return uint32_ptr;
} /* }}} */

/* Returns the AS number of the ip_address using the port to connect
	the ip2asn daemon. */
int dtrack_get_asn_from_ip(char *ip_address, int port){
    int client_socket;
    struct sockaddr_in server_address;
    int buffer_size = 1024;
    char buffer[buffer_size];
	memset(&buffer, 0, buffer_size);

    if ((client_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
        logd(LOG_INFO, "Failed to create asn socket!");
        return 0;
    }

    // Configure the server address
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(port);
    server_address.sin_addr.s_addr = inet_addr("127.0.0.1");

    // Encode the IP address as data to send in the UDP packet
    char* message = ip_address;

    // Send the UDP packet to the server
    if (sendto(client_socket, message, strlen(message), 0, (struct sockaddr*)&server_address, sizeof(server_address)) < 0) {
		logd(LOG_INFO, "Failed to send asn udp packet!");
        return 0;
    }

    // Receive the response from the server
    int len = sizeof(server_address);
    if (recvfrom(client_socket, buffer, buffer_size, 0, (struct sockaddr*)&server_address, &len) < 0) {
        logd(LOG_INFO, "Failed to receive asn udp packet!");
        return 0;
    }
    //logd(LOG_INFO,"%s: ip=%s buffer=%s\n", __func__, ip_address, buffer);

    // Parse the response
    int response = atoi(buffer);

    close(client_socket);
    return response;
}

int dtrack_get_path_first_asn(struct path *path, struct dtrack *dt){
	char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
	int first_asn = 0;
	for(int j = 0; j < path_length(path); j++) {
		struct pathhop *hop = path_get_pathhop(path, j);
		first_asn = dtrack_get_hop_asn(hop, dt);
		if(first_asn > 0) break;
	}
	return first_asn;
}

int dtrack_get_hop_asn(struct pathhop *hop, struct dtrack *dt){
	char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
	int asn = 0;
	for(int j = 0; j < pathhop_nifaces(hop); j++) {
		uint32_t ip = pathhop_get_iface_ip_from_hop(hop, j);
		if(ip == UINT32_MAX) continue;
		inet_ntop(AF_INET, &ip, ip_str, INET_ADDRSTRLEN);
		asn = dtrack_get_asn_from_ip(ip_str, dt->ip2asn_port);
		//logd(LOG_INFO,"%s: %s %d\n", __func__, ip_str, asn);
		if(asn > 0) break;
	}
	return asn;
}

int dtrack_check_asn_in_path(struct path *path, int target_asn, 
		struct dtrack *dt){
	
	char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
	int asn = 0;
	for(int j = 0; j < path_length(path); j++) {
		struct pathhop *hop = path_get_pathhop(path, j);
		asn = dtrack_get_hop_asn(hop, dt);
		if(asn == target_asn) return 1;
	}
	return 0;
}

void dtrack_log_line(const char *func, int line, char *text){
	char *timestr = dtrack_ident_str();
	logd(LOG_INFO, "%s:%d: %s (%s)\n", func, line, text, timestr);
	free(timestr);
}

struct eventreq* dtrack_eventreq_create(struct path *old, struct path *new,
	uint32_t dst, char *timestr){
		struct eventreq *evr = malloc(sizeof(struct eventreq));

		struct path *oldpath_copy = path_create_copy(old);
		struct path *newpath_copy = path_create_copy(new);
		evr->oldpath = oldpath_copy;
		evr->newpath = newpath_copy;
		evr->dst = dst;
		evr->timestr = strdup(timestr);

		return evr;
}

void dtrack_eventreq_destroy(struct eventreq *evr){
	path_destroy(evr->oldpath);
	path_destroy(evr->newpath);
	free(evr->timestr);
	free(evr);
}
