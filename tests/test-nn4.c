#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <arpa/inet.h>

#include "src/timespec.h"
#include "src/nn4.h"
#include "src/opts.h"
#include "src/log.h"

#define LINELEN 4096
#define NTESTS 4

static char *nn4_data_file = "../data/dmap.t1.m1000.a6.d2419200.k604800.c200000.w86400.n10.cnt1800.preproc";
static int nn4_data_horizon = 1800;

static double ages[NTESTS] = { 0, 0, 0, 2*86400 };
static double prev[NTESTS] = { 0, 0, 0.022, 1.0 };
static int changes[NTESTS] = { 0, 1, 2, 0 };
static int instances[NTESTS] = { 0, 0, 0, 0 };
/* results[0] is the average prediction over the whole input file
 * dmap.t1.m1000.a6.d2419200.k604800.c200000.w86400.n10.cnt1800.preproc */
static double results[NTESTS] = { 0.047106, 96988.000000/140065, 1659.000000/15092,
		50168304.000000/4560556338LL };

void test1(void);

int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "test-nn4.log", 1, 1024*1024*16);

	test1();

	log_destroy();
	exit(EXIT_SUCCESS);
}

void test1(void) /* {{{ */
{
	printf("##### test-nn4 1 #####\n");

	struct opts *opts = malloc(sizeof(struct opts));
	opts->iface = NULL;
	opts->dstcnt = 0;
	opts->dstlist = NULL;
	opts->probing_budget = 0;
	opts->min_probe_period = 0;
	opts->max_probe_period = 0;
	opts->nn4_fn = nn4_data_file;
	opts->nn4_prediction_horizon = nn4_data_horizon;
	opts->paristr_path = NULL;
	opts->newpath_post = NULL;
	opts->output_pfx = NULL;

	struct nn4 *nn4 = nn4_create(opts);
	free(opts);
	if(!nn4) goto out;

	for(int i = 0; i < NTESTS; i++) {
		double p = nn4_predict(nn4, ages[i], prev[i], changes[i],
				instances[i]);
		if(fabs(p - results[i]) > 1e-6) {
			printf("%g %g %d\n", p, results[i], i);
			printf("%s:%d: fail\n", __FILE__, __LINE__);
		}
	}

	nn4_destroy(nn4);
	return;

	out:
	logea(__FILE__, __LINE__, "fatal error");
} /* }}} */

