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
printf("		 -s FILE -S SECS -p PATH\n");
printf("		 [-a INT] [-C PATH] [-T TOOLS] [-o DIR] [-P] [-R PERIOD]\n");
printf("		 [-A PERIOD] [-t] [-L] [-r PATH] [-f PATH] [-x ID]\n");
printf("		 [-H FLOAT] [-G] [-t] [-F] [-Z TTL] [-U ALGORITHM] [-K PORT] [-N PORT] [-I] [-D]\n");
printf("		 -y or -p is required\n");
printf("\n");
printf("\t-d FILE\t\tFILE of destinations to probe, one IPv4 per line.\n");
printf("\t\t\tmaximum number of destinations is %d.\n", OPTS_MAX_DSTS);
printf("\t-i DEV\t\tuse network DEV (e.g., eth0).\n");
printf("\t-l RATE\t\tprobing RATE to track changes (probes/second).\n");
printf("\t-L\t\tinclude remapping costs in probing budget [default=false]\n");
printf("\t-m SECS\t\tprobe paths at most every SECS.\n");
printf("\t-M SECS\t\tprobe paths at least every SECS.\n");
//printf("\t-T TOOLS\tremap tools (0 remaprt, 1 scamper [def], 2 fast-mda\n");
printf("\t-s FILE\t\tpreprocessed data for NN4 (format is specific).\n");
printf("\t-S SECS\t\tprediction horizon used in -s FILE.\n");
printf("\t-p PATH\t\tpath to scamper executable.\n");
printf("\t-r PATH\t\tpath to remaproute executable.\n");
printf("\t-y PATH\t\tpath to fastmda executable.\n");
printf("\t-f PATH\t\tpath to the lock file [default=%s]\n", DEFAULT_LOCKFILE);
printf("\t-x ID\t\tICMP base ID used in detection probes: # used [base,base+3].\n");
printf("\t-a INT\t\tnum of paths to store in alias database [default=10].\n");
printf("\t-C PATH\t\thttp path where new paths should be posted.\n");
printf("\t-o DIR\t\toutput directory.\n");
printf("\t-P\t\tdump results for each probe sent.\n");
printf("\t-R PERIOD\tdump probing rates every PERIOD seconds.\n");
printf("\t-A PERIOD\trealloc rates every PERIOD seconds [default=60].\n");
printf("\t-H PERIOD\thistory for average remapping cost [default=86400.0]\n");
printf("\t-G\t\tallocate the same probing rate to all paths [disabled]\n");
printf("\t-t\t\ttest run. measure once and exit.\n");
printf("\t-F\t\tEnables event module to verify intersecting paths\n");
printf("\t-Z TTL\t\tDTrack sends probes from TTL [default=1]\n");
printf("\t-U ALGORITHM\t\tprobing algorithm(0 per-link [def], 1 per-hop).\n");
printf("\t-K Port\t\tPort to send commands to scamper (0 [def]: uses -p to trigger measurements).\n");
printf("\t-N Port\t\tPort to send IP to IP2ASN daemon.\n");
printf("\t-I\t\tPriorize intersecting paths when probing with routing event module.\n");
printf("\t-D Output path diffs.\n");
}

struct opts * opts_parse(int argc, char **argv)
{
	unsigned char opt;
	char *optstring = "d:i:l:Lm:M:T:s:S:p:r:y:f:x:C:o:PR:H:tA:GFZ:U:K:N:DI";

	struct opts *opts = malloc(sizeof(struct opts));
	if(!opts) logea(__FILE__, __LINE__, NULL);
	opts->priorize_intersecting_paths = 0;
	opts->dstlist = NULL;
	opts->dstcnt = 0;
	opts->iface = NULL;
	opts->probing_budget = 0;
	opts->budget_control = 0;
	opts->min_probe_period = 0;
	opts->max_probe_period = 0;
	opts->remap_tools = 0;
	opts->nn4_fn = NULL;
	opts->nn4_prediction_horizon = 0;
	opts->skip_tracking = 0;
	opts->scamper_path = NULL;
	opts->remaprt_path = NULL;
	opts->fastmda_path = NULL;
	opts->lockfile_path = strdup(DEFAULT_LOCKFILE);
	opts->lockfile_fd = -1;
	opts->icmpid = getpid();
	opts->newpath_post = NULL;
	opts->output_dir = NULL;
	opts->output_probes = 0;
	opts->output_rates_period = 0;
	opts->realloc_period = 60;
	timespec_fromdouble(86400.0, &opts->rmpcost_hist);
	opts->num_path_aliases = 10;
	opts->homogeneous_rates = 0;
	opts->routing_event_module = 0;
	opts->initial_ttl = 1;
	opts->probing_algorithm = 0;
	opts->scamper_port = 0;
	opts->ip2asn_port = 0;
	opts->output_diff = 0;

	while((opt = getopt(argc, argv, optstring)) != 255) {
		struct stat statbuf;
		switch(opt) {
		case 'D':
			opts->output_diff = 1;
			break;
		case 'Z':
			opts->initial_ttl = atoi(optarg);
			break;
		case 'F':
			opts->routing_event_module = 1;
			break;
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
		case 's':
			opts->nn4_fn = strdup(optarg);
			if(!opts->nn4_fn) logea(__FILE__, __LINE__, NULL);
			break;
		case 'S':
			opts->nn4_prediction_horizon = atof(optarg);
			break;
		case 'p':
			if(access(optarg, R_OK | X_OK)) goto out_eval;
			opts->scamper_path = strdup(optarg);
			opts->remap_tools |= PROBER_REMAP_SCAMPER;
			if(!opts->scamper_path) logea(__FILE__, __LINE__,NULL);
			break;
		case 'r':
			if(access(optarg, R_OK | X_OK)) goto out_eval;
			opts->remaprt_path = strdup(optarg);
			opts->remap_tools |= PROBER_REMAP_REMAPRT;
			if(!opts->remaprt_path) logea(__FILE__, __LINE__,NULL);
			break;
		case 'y':
			//if(access(optarg, R_OK | X_OK)) goto out_eval; //runs from docker
			opts->fastmda_path = "docker run --rm ghcr.io/dioptra-io/fast-mda-traceroute ";
			opts->remap_tools |= PROBER_REMAP_FAST_MDA;
			if(!opts->fastmda_path) logea(__FILE__, __LINE__,NULL);
			break;
		case 'f':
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
		case 't':
			opts->skip_tracking = 1;
			break;
		case 'U':
			opts->probing_algorithm = atoi(optarg);
			break;
		case 'K':
			opts->scamper_port = atoi(optarg);
			break;
		case 'N':
			opts->ip2asn_port = atoi(optarg);
			break;
		case 'I':
			opts->priorize_intersecting_paths = 1;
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
			!(opts->remap_tools & PROBER_REMAP_FAST_MDA ||
			opts->remap_tools & PROBER_REMAP_SCAMPER)) goto out_destroy;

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
	if(opts->scamper_path) free(opts->scamper_path);
	if(opts->remaprt_path) free(opts->remaprt_path);
	if(opts->nn4_fn) free(opts->nn4_fn);
	if(opts->dstlist) free(opts->dstlist);
	if(opts->iface) free(opts->iface);
	if(opts->lockfile_path) free(opts->lockfile_path);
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

