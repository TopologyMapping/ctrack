#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>
#include <sys/stat.h>

#include <arpa/inet.h>

#include "prober.h"
#include "timespec.h"
#include "log.h"
#include "opts.h"

#define DEFAULT_LOCKFILE "/tmp/ctrack.lock"

/*****************************************************************************
 * static declarations
 ****************************************************************************/
extern char *optarg;
extern int optind, opterr, optopt;

static int read_dst_list(struct opts *opts, char *optarg);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
void opts_usage(int argc, char **argv)
{
printf("\nusage: %s -d FILE -i DEV -l RATE -m SECS -M SECS ", argv[0]);
printf("-s FILE -S SECS -p PATH\n");
printf("         [-a INT] [-C PATH] [-T TOOLS] [-o DIR] [-P] [-R PERIOD]\n");
printf("         [-A PERIOD] [-t] [-L] [-r PATH] [-f PATH] [-x ID]\n");
printf("         [-H FLOAT] [-G] [-E FILE] [-I]\n");
printf("\n");
printf("\t-d FILE\t\tFILE of destinations to probe, one IPv4 per line.\n");
printf("\t\t\tmaximum number of destinations is %d.\n", OPTS_MAX_DSTS);
printf("\t-i DEV\t\tuse network DEV (e.g., eth0).\n");
printf("\t-l RATE\t\tprobing RATE to track changes (probes/second).\n");
printf("\t-L\t\tinclude remapping costs in probing budget [default=false]\n");
printf("\t-m SECS\t\tprobe paths at most every SECS.\n");
printf("\t-M SECS\t\tprobe paths at least every SECS.\n");
printf("\t-T TOOLS\tremap tools (0 remaprt [def], 1 paristr, 2 both).\n");
printf("\t-s FILE\t\tpreprocessed data for NN4 (format is specific).\n");
printf("\t-S SECS\t\tprediction horizon used in -s FILE.\n");
printf("\t-p PATH\t\tpath to paris-traceroute executable.\n");
printf("\t-r PATH\t\tpath to remaproute executable.\n");
printf("\t-f PATH\t\tpath to the lock file [default=%s]\n", DEFAULT_LOCKFILE);
printf("\t-J Skip x fields in -E file\n");
printf("\t-x ID\t\tICMP ID used in detection probes.\n");
printf("\t-a INT\t\tnum of paths to store in alias database [default=10].\n");
printf("\t-C PATH\t\thttp path where new paths should be posted.\n");
printf("\t-o DIR\t\toutput directory.\n");
printf("\t-P\t\tdump results for each probe sent.\n");
printf("\t-R PERIOD\tdump probing rates every PERIOD seconds.\n");
printf("\t-A PERIOD\trealloc rates every PERIOD seconds [default=60].\n");
printf("\t-H PERIOD\thistory for average remapping cost [default=86400.0]\n");
printf("\t-G\t\tallocate the same probing rate to all paths [disabled]\n");
printf("\t-Z IP:PORT\tsource of OOB signals, use FILE if -E [disabled]\n");
printf("\t-E FILE\t\temulate DTrack on traces in FILE [disabled]\n");
printf("\t-I\t\tignore signals [honor signals]\n");
printf("\t-t\t\ttest run. measure once and exit.\n");
}

struct opts * opts_parse(int argc, char **argv)
{
	char opt;
	char *optstring = "d:i:l:Lm:M:T:s:S:p:r:f:J:x:C:o:PR:H:tA:GE:I";

	struct opts *opts = malloc(sizeof(struct opts));
	if(!opts) logea(__FILE__, __LINE__, NULL);
	opts->dstlist = NULL;
	opts->dstcnt = 0;
	opts->iface = NULL;
	opts->probing_budget = 0;
	opts->budget_control = 0;
	opts->min_probe_period = 0;
	opts->max_probe_period = 0;
	opts->remap_tools = PROBER_REMAP_REMAPRT;
	opts->nn4_fn = NULL;
	opts->nn4_prediction_horizon = 0;
	opts->paristr_path = NULL;
	opts->remaprt_path = NULL;
	opts->lockfile_path = strdup(DEFAULT_LOCKFILE);
	opts->lockfile_fd = -1;
	opts->num_path_aliases = 10;
	opts->newpath_post = NULL;
	opts->output_dir = NULL;
	opts->output_probes = 0;
	opts->output_rates_period = 0;
	opts->realloc_period = 60;
	timespec_fromdouble(86400.0, &opts->rmpcost_hist);
	opts->homogeneous_rates = 0;
	opts->skip_tracking = 0;
	opts->signals_source = NULL;
	opts->emulator_paths_fn = NULL;
	opts->ignore_signals = 0;
        opts->skip_fields = 0;

	while((opt = getopt(argc, argv, optstring)) != -1) {
		struct stat statbuf;
		switch(opt) {
		case 'd':
			if(read_dst_list(opts, optarg)) goto out_eval;
			break;
		case 'i':
			opts->iface = strdup(optarg);
			if(!opts->iface) logea(__FILE__, __LINE__, NULL);
			break;
		case 'l':
			opts->probing_budget = atof(optarg);
			if(opts->probing_budget <= 0) goto out_eval;
			break;
		case 'L':
			opts->budget_control = 1;
			break;
		case 'm':
			opts->min_probe_period = atoi(optarg);
			if(opts->min_probe_period <= 0) goto out_eval;
			break;
		case 'M':
			opts->max_probe_period = atoi(optarg);
			if(opts->max_probe_period <= 0) goto out_eval;
			break;
		case 'T':
			switch(atoi(optarg)) {
			case 0:
				opts->remap_tools = PROBER_REMAP_REMAPRT;
				break;
			case 1:
				opts->remap_tools = PROBER_REMAP_PARISTR;
				break;
			case 2:
				opts->remap_tools = PROBER_REMAP_REMAPRT |
						PROBER_REMAP_PARISTR;
				break;
			default:
				goto out_eval;
			}
			break;
		case 's':
			opts->nn4_fn = strdup(optarg);
			if(!opts->nn4_fn) logea(__FILE__, __LINE__, NULL);
			break;
		case 'S':
			opts->nn4_prediction_horizon = atof(optarg);
			break;
		case 'p':
			if(access(optarg, R_OK | X_OK)) goto out_eval;
			opts->paristr_path = strdup(optarg);
			if(!opts->paristr_path) logea(__FILE__, __LINE__,NULL);
			break;
		case 'r':
			if(access(optarg, R_OK | X_OK)) goto out_eval;
			opts->remaprt_path = strdup(optarg);
			if(!opts->remaprt_path) logea(__FILE__, __LINE__,NULL);
			break;
		case 'f':
			/* if(access(optarg, R_OK | X_OK)) goto out_eval; */
			assert(opts->lockfile_path);
			free(opts->lockfile_path);
			opts->lockfile_path = strdup(optarg);
			if(!opts->lockfile_path) logea(__FILE__, __LINE__, NULL);
			break;
		case 'x': {
			int icmpid = atoi(optarg);
			if(icmpid == 0 || icmpid > UINT16_MAX) goto out_eval;
			opts->icmpid = (uint16_t)icmpid;
			break;
		}
		case 'a':
			opts->num_path_aliases = atoi(optarg);
			if(opts->num_path_aliases <= 0) goto out_eval;
			break;
		case 'C':
			opts->newpath_post = strdup(optarg);
			if(!opts->newpath_post) logea(__FILE__, __LINE__,NULL);
			break;
		case 'o':
			stat(optarg, &statbuf);
			if(!S_ISDIR(statbuf.st_mode)) goto out_eval;
			opts->output_dir = strdup(optarg);
			if(!opts->output_dir) logea(__FILE__, __LINE__, NULL);
			break;
		case 'P':
			opts->output_probes = 1;
			break;
		case 'R':
			opts->output_rates_period = atoi(optarg);
			if(opts->output_rates_period <= 0) goto out_eval;
			break;
		case 'A':
			opts->realloc_period = atoi(optarg);
			if(opts->realloc_period <= 1) goto out_eval;
			break;
		case 'H':
			if(atof(optarg) < 60) goto out_eval;
			timespec_fromdouble(atof(optarg), &opts->rmpcost_hist);
			break;
		case 'G':
			opts->homogeneous_rates = 1;
			break;
		case 'Z':
			opts->signals_source = strdup(optarg);
			if(!opts->signals_source) logea(__FILE__, __LINE__, NULL);
			break;
		case 'E':
			stat(optarg, &statbuf);
			if(!S_ISREG(statbuf.st_mode)) goto out_eval;
			opts->emulator_paths_fn = strdup(optarg);
			if(!opts->emulator_paths_fn) logea(__FILE__, __LINE__, NULL);
			break;
		case 'I':
			opts->ignore_signals = 1;
			break;
		case 't':
			opts->skip_tracking = 1;
			break;
		case 'J':
			opts->skip_fields = atoi(optarg);
			break;

		default:
			goto out_eval;
			break;
		}
	}

	if(opts->dstlist == NULL || opts->iface == NULL ||
			opts->probing_budget == 0 ||
			opts->min_probe_period == 0 ||
			opts->max_probe_period == 0 ||
			opts->nn4_fn == NULL ||
			opts->nn4_prediction_horizon == 0 ||
			opts->paristr_path == NULL) goto out_destroy;

	return opts;

	out_eval:
	loge(LOG_FATAL, __FILE__, __LINE__);
	logd(LOG_FATAL, "invalid value for parameter -%c\n", opt);
	fprintf(stderr, "invalid value for parameter -%c\n", opt);
	out_destroy:
	opts_destroy(opts);
	return NULL;
}

void opts_destroy(struct opts *opts)
{
	if(opts->output_dir) free(opts->output_dir);
	if(opts->newpath_post) free(opts->newpath_post);
	if(opts->paristr_path) free(opts->paristr_path);
	if(opts->remaprt_path) free(opts->remaprt_path);
	if(opts->lockfile_path) free(opts->lockfile_path);
	if(opts->signals_source) free(opts->signals_source);
	if(opts->emulator_paths_fn) free(opts->emulator_paths_fn);
	if(opts->nn4_fn) free(opts->nn4_fn);
	if(opts->dstlist) free(opts->dstlist);
	if(opts->iface) free(opts->iface);
	free(opts);
}

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static int read_dst_list(struct opts *opts, char *optarg)
{
	int ndsts = 0;
	char line[OPTS_DST_LINELENGTH];
	FILE *fd = fopen(optarg, "r");
	if(!fd) goto out;

	opts->dstlist = malloc(OPTS_MAX_DSTS * sizeof(uint32_t));
	if(!opts->dstlist) logea(__FILE__, __LINE__, NULL);

	while(fgets(line, OPTS_DST_LINELENGTH, fd)) {
		if(ndsts >= OPTS_MAX_DSTS) {
			logd(1, "maximum number of destinations is %d.\n",
					OPTS_MAX_DSTS);
			logd(1, "you can change OPTS_MAX_DSTS in opts.h\n");
			logd(1, "running with the first %d destinations\n",
					OPTS_MAX_DSTS);
			break;
		}
		if(strchr(line, '\n')) *strchr(line, '\n') = '\0';
		if(strchr(line, '\r')) *strchr(line, '\r') = '\0';
		int r = inet_pton(AF_INET, line, &(opts->dstlist[ndsts]));
		if(r != 1) goto out_list;
		ndsts++;

	}
	opts->dstcnt = ndsts;
	logd(LOG_INFO, "%s: %d destinations.\n", __func__, ndsts);

	fclose(fd);
	return 0;

	out_list:
	loge(LOG_FATAL, __FILE__, __LINE__);
	logd(LOG_FATAL, "input line: [%s]\n", line);
	free(opts->dstlist);
	fclose(fd);
	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	return -1;
}

