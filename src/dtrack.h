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

#define DTRACK_MAX_PARISTR 1

struct dtrack {
	uint32_t *dstlist;
	int dstcnt;
	double budget;
	int minperiod;
	int maxperiod;
	struct timespec tstamp;
	uint32_t flags;

	struct pavl_table *retrace_all;
	struct dlist *retrace_fifo;
	struct pavl_table *retrace_curr;
	int pending_probes;

	struct pavl_map *dst2path;
	struct pavl_map *iface2info;
	struct pathdb *pathdb;

	struct alloc *alloc;
	struct seq *seq;
	struct prober *prober;
	
	char *newpath_post;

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
