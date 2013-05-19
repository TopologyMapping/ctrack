#ifndef __DTRACK_H__
#define __DTRACK_H__

#include <pthread.h>
#include <inttypes.h>
#include <time.h>

#include "map.h"
#include "opts.h"
#include "prober.h"
#include "seq.h"

#define DTRACK_FLAG_STOP 1

#define DTRACK_MAX_PARISTR_INSTANCES 5

struct dtrack {
	/* configuration: */
	uint32_t *dstlist;
	int dstcnt;
	double budget;
	int minperiod;
	int maxperiod;
	uint32_t flags;

	/* state: */
	struct timespec tstamp;
	struct timespec realloc_tstamp;
	struct timespec realloc_period;
	int pending_probes;

	/* remapping queues: */
	struct pavl_table *retrace_all;
	struct dlist *retrace_fifo;
	struct pavl_table *retrace_curr;
	int rmpLogCnt;

	/* topology data: */
	struct pavl_map *dst2path;
	struct pavl_map *iface2info;
	struct pathdb *pathdb;

	/* helper modules: */
	struct alloc *alloc;
	struct seq *seq;
	struct prober *prober;
	
	/* output: */
	char *newpath_post;
	struct cyclic *pathfd;
	struct cyclic *probefd;

	/* threading: */
	pthread_t thread;
	pthread_mutex_t mutex;
};

struct ifinfo {
	int refs;
	struct timespec tstamp;
};

struct dtrack * dtrack_create(const struct opts *opts);
void dtrack_destroy(struct dtrack *dt);

#endif
