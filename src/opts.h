#ifndef __OPTS_H__
#define __OPTS_H__

#include <inttypes.h>
#include <time.h>

#define OPTS_MAX_DSTS (1<<20)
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
	/* remapping tools to use (-T) */
	int remap_tools;
	/* file containing path stability history for NN4 (-s) */
	char *nn4_fn;
	/* prediction horizon used in nn4fn (-S) */
	double nn4_prediction_horizon;
	/* do not track, just measure paths once then exit (-t) */
	int skip_tracking;
	/* path to paris-traceroute executable (-p) */
	char *paristr_path;
	/* path to remaproute executable (-r) */
	char *remaprt_path;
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
	/* alocate same probing rates to all paths (-G) */
	int homogeneous_rates;
	/* source of out-of-band signals (-Z).
	 * this should be specified as IP:PORT.  a thread will be
	 * created to recv data relative to OOB signals (which will
	 * trigger remappings).  */
	char *signals_source;
	/* paths file to use for emulation (-E).
	 * a number of fields can be ignored in the beginning of
	 * each line (to account for different versions of DTrack
	 * tacking different amounts of metadata in the beginning of
	 * lines).  the emulator also takes OOB signals in
	 * a specific column (should have 0 or 1 values).  see
	 * constants in prober-emu.c.  */
	char *emulator_paths_fn;
	/* honor signals by default, but can ignore (-I) */
	int ignore_signals;
	int skip_fields;
};

/* prints command line parameter information. */
void opts_usage(int argc, char **argv);

/* returns NULL on error, otherwise a complete instance of struct opts. */
struct opts * opts_parse(int argc, char **argv);

/* frees memory used by opts */
void opts_destroy(struct opts *opts);

#endif
