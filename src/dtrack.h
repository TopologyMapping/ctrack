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
	uint32_t flags;

	/* state: */
	struct timespec tstamp;
	struct timespec realloc_tstamp;
	struct timespec realloc_period;
	int pending_probes;

	/* remapping queues: */
	struct pavl_map *retrace_all;
	struct pavl_map *retrace_curr;
	struct dlist *retrace_fifo;

	/* topology data: */
	struct pavl_map *dst2path;
	struct pavl_map *iface2info;
	struct pathdb *pathdb;

	/* helper modules: */
	struct alloc *alloc;
	struct seq *seq;
	struct prober *prober;
	struct prober *remap_prober;
	struct rmpcost *rmpcost;

	/* output: */
	char *newpath_post;
	struct cyclic *pathfd;
	struct cyclic *probefd;
	struct cyclic *eventsfd;

	/* threading: */
	pthread_t thread;
	pthread_mutex_t mutex;

	/* routing event */
	struct dlist *routing_event_fifo;
	struct event *routing_event_curr;
	uint64_t next_routing_event_id;
};

struct ifinfo {
	int refs;
	struct timespec tstamp;
};

struct intersection {
	int * intersects;
	int pos; // Next free position
	int already_queued;
};

struct dtrack * dtrack_create(struct opts *opts);
void dtrack_destroy(struct dtrack *dt);

#endif
