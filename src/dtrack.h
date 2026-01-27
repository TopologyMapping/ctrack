#ifndef __DTRACK_H__
#define __DTRACK_H__

#include <pthread.h>
#include <inttypes.h>
#include <time.h>

#include "map.h"
#include "opts.h"
#include "prober.h"
#include "seq.h"
#include "events.h"

#define DTRACK_FLAG_STOP 1
#define DTRACK_FLAG_DONE 2
#define DTRACK_FLAG_HOMOGENEOUS_RATES 4

#define DTRACK_SCAMPER_INSTANCES 100
#define DTRACK_PROBE_STATUS_MATCH 0
#define DTRACK_PROBE_STATUS_CHANGE 1
#define NO_ROUTING_EVENT 0

struct dtrack {
	/* configuration: */
	uint32_t *dstlist;
	int dstcnt;
	double budget;
	double budgetfull;
	double budgetfix;
	int budgetctrl;
	int minperiod;
	int maxperiod;
	int tools;
	int routing_event_module;
	int initial_rates_updated;
	int initial_ttl;
	int probing_algorithm;
	int priorize_intersecting_paths;
	uint32_t flags;

	/* state: */
	struct timespec tstamp;
	struct timespec realloc_tstamp;
	struct timespec realloc_period;
	int pending_probes;
	int ev_pending_probes;

	/* remapping queues: */
	struct pavl_map *retrace_all;
	struct pavl_map *retrace_curr;
	struct dlist *retrace_fifo;
	struct dlist *retrace_fifo_events;

	/* topology data: */
	struct pavl_map *dst2path;
	struct pavl_map *iface2info;
	struct pavl_map *iface2infoev;
	struct pathdb *pathdb;

	/* helper modules: */
	struct alloc *alloc;
	struct seq *seq;
	struct prober *prober;
	struct rmpcost *rmpcost;

	/* output: */
	char *newpath_post;
	struct cyclic *pathfd;
	struct cyclic *probefd;
	struct cyclic *eventsfd;
	struct cyclic *difffd;
	int print_diff;

	/* threading: */
	pthread_t thread;
	pthread_t thread_events;
	pthread_mutex_t mutex;
	pthread_cond_t cond_dtrack;
	pthread_cond_t cond_events;
	pthread_cond_t cond_evprobe;

	/* routing event: */
	struct dlist *events_fifo;
	struct dlist *routing_event_waiting;
	struct dlist *routing_event_remapping;
	struct event *routing_event_curr;
	uint64_t next_routing_event_id;
	struct dlist *events_history;


	/* ip2asn: */
	int ip2asn_port;
};

struct ifinfo {
	int refs;
	struct timespec tstamp;
};

struct ifinfoev{
	int refs;
	struct pavl_map *dst2path; 
};

struct dtrack * dtrack_create(struct opts *opts);
void dtrack_destroy(struct dtrack *dt);
void dtrack_store_probe(const struct dtrack *dt,
		struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, int status, const char *timestr,
		uint64_t id);
void dtrack_retrace_enqueue(struct dtrack *dt, int tools, /*{{{*/
		uint32_t dst, uint8_t ttl, const char *timestr, int from_ev);

#endif
