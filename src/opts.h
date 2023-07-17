#ifndef __OPTS_H__
#define __OPTS_H__

#include <inttypes.h>
#include <time.h>

#define OPTS_MAX_DSTS (1<<16)
#define OPTS_DST_LINELENGTH 96

struct opts {
	/* list of destinations to probe (-d) */
	uint32_t *dstlist;
	/* the number of destinations in dst_list */
	int dstcnt;
	/* interface to use for measurements (-i) */
	char *iface;
	/* probing budget, in probes per second (-l) */
	double probing_budget;
	/* probing budget to cover detect and remapping costs (-L) */
	int budget_control;
	/* minimum path inter-probing period, in seconds (-m) */
	int min_probe_period;
	/* maximum path inter-probing period, in seconds (-M) */
	int max_probe_period;
	/* remapping tools -- composed by -p, -r and -y */
	int remap_tools;
	/* file containing path stability history for NN4 (-s) */
	char *nn4_fn;
	/* prediction horizon used in nn4fn (-S) */
	double nn4_prediction_horizon;
	/* do not track, just measure paths once then exit (-t) */
	int skip_tracking;
	/* path to paris-traceroute executable (-p) */
	char *scamper_path;
	/* path to remaproute executable (-r) */
	char *remaprt_path;
	/* path to fast_mda executable (-y) */
	char *fastmda_path;
	/* path to the lock file (-f) */
	char *lockfile_path;
	/* lock file (-f, like above) */
	int lockfile_fd;
	/* icmp id used in detection probes (-x) */
	uint16_t icmpid;
	/* http path to post new paths (-C) */
	char *newpath_post;
	/* prefix for output file names (-o); paths, probes, and rates */
	char *output_dir;
	/* whether to dump results for each probe (-P) */
	int output_probes;
	/* period used to print allocated rates (-R), zero disables */
	int output_rates_period;
	/* period at which to realloc probing rates (-A) */
	int realloc_period;
	/* history for computing average remapping cost (-H) */
	struct timespec rmpcost_hist;
	/* number of path aliases to store in database (-a) */
	/* This is mainly to control overall memory utilization by
	 * ctrack.  Each path takes around 4KB to store. Note that
	 * this gets pretty hefty as the number of destination
	 * increases. */
	int num_path_aliases;
	/* Define the strategy to probe paths (-U)
	- 0 (per-link): decides where to send a probe based on hop sharing across all destinations. 
	                In other words, if a hop to a destination is probed and the hop is shared 
					over multiple destinations, dtrack updates the hop as probed for all 
					destinations. Usually probe hops near to the end of a path.
	- 1 (per-hop):  decides where to send a probe based only on information about a specific path. 
				    In other words, probing a hop on a path does not update the same hop on other
					paths as probed. Usually probe hops equally.
	*/
	int probing_algorithm;
	/* alocate same probing rates to all paths (-G) */
	int homogeneous_rates;

	/* Forces DTrack remap all destinations that contains a hop
	 * recently changed. (-F) */
	int routing_event_module;
   
	/* Sends probe starting from a particular ttl (-Z) */
	int initial_ttl;

	/* Port used to send commands to scamper daemon (-K) */
	int scamper_port;

	/* DTrack enqueues intersecting paths in the begining of the queue (TODO: parameter) */
	int priorize_intersecting_paths;

	 /* Verifies if there is a start transaction (-I) */
	uint64_t start_transaction_id;

	/* ip2asn port to query IP address */
	int ip2asn_port;
};

/* prints command line parameter information. */
void opts_usage(int argc, char **argv);

/* returns NULL on error, otherwise a complete instance of struct opts. */
struct opts * opts_parse(int argc, char **argv);

/* frees memory used by opts */
void opts_destroy(struct opts *opts);

#endif
