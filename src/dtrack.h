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
	int overlap_remap;
	int initial_rates_updated;
	int first_ttl;
	int probing_algorithm;
	int priorize_intersecting_paths;
	uint32_t flags;

	/* state: */
	struct timespec tstamp;
	struct timespec realloc_tstamp;
	struct timespec realloc_period;
	int pending_probes;
	int remap_pending_probes;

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
	uint64_t transaction_id;

	/* output: */
	char *newpath_post;
	struct cyclic *pathfd;
	struct cyclic *probefd;
	struct cyclic *remapfd;
	struct cyclic *lczfd;

	/* overlap control: */
	uint8_t *overlap_budget;
	struct timespec tstamp_overlap_refresh;

	/* Epoch management: */
	struct pavl_map *epoch_set;
	short int epoch_lock;
	short int epoch_pending_stack;
	uint64_t curr_remap_transaction_id;

	/* threading: */
	pthread_t thread;
	pthread_mutex_t mutex;
	pthread_mutex_t remap_mutex;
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

struct dtrack * dtrack_create(const struct opts *opts);
void dtrack_destroy(struct dtrack *dt);

#endif
