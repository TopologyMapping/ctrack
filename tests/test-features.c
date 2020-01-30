#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <arpa/inet.h>

#ifdef __FreeBSD__
        #include <sys/types.h>
        #include <sys/socket.h>
        #include <netinet/in.h>
#endif

#include "src/timespec.h"
#include "src/featcalc.h"
#include "src/opts.h"
#include "src/log.h"

#define FEATCALC_HISTORY 86400

#define LINELEN 4096

void test1(void);
void test2(void);

int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "test-features.log", 1, 1024*1024*16);

	test1();
	test2();

	log_destroy();
	exit(EXIT_SUCCESS);
}

void test1(void) /* {{{ */
{
	printf("##### test-features 1 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	path_alias_set(p1, 0);
	path_alias_set(p2, 1);

	struct opts *opts = malloc(sizeof(struct opts));
	opts->iface = NULL;
	opts->dstcnt = 1;
	opts->dstlist = malloc(sizeof(uint32_t));
	inet_pton(AF_INET, "11.11.11.11", opts->dstlist);
	opts->probing_budget = 10.0;
	opts->min_probe_period = 500.0;
	opts->max_probe_period = 5.0;
	opts->nn4_fn = NULL;
	opts->nn4_prediction_horizon = FEATCALC_HISTORY;
	opts->paristr_path = NULL;
	opts->remaprt_path = NULL;
	opts->newpath_post = NULL;
	opts->output_dir = NULL;

	struct timespec now;
	timespec_fromdouble(FEATCALC_HISTORY*2, &now);
	struct featcalc *a = featcalc_create(opts, now);
	opts_destroy(opts);

	double prev, age;
	int nchanges, ninstances;
	featcalc_update(a, now, p1);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 0.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 0.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 1) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*2 + 1.0, &now);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 1.0/FEATCALC_HISTORY) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 1.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 1) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*3, &now);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 1.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != FEATCALC_HISTORY) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*3+1, &now);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 1.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != FEATCALC_HISTORY+1)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*4, &now);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 1.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != FEATCALC_HISTORY*2)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*4, &now);
	featcalc_update(a, now, p2);
	featcalc_features(a, now, p2, &age, &prev, &nchanges, &ninstances);
	if(prev != 0.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 0.0) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 1) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*5-1, &now);
	featcalc_features(a, now, p2, &age, &prev, &nchanges, &ninstances);
	if(prev != (FEATCALC_HISTORY-1)/(double)FEATCALC_HISTORY)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != FEATCALC_HISTORY-1)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 1) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 0) printf("%s:%d: fail\n", __FILE__, __LINE__);

	path_destroy(p1);
	path_destroy(p2);
	featcalc_destroy(a);
} /* }}} */

void test2(void) /* {{{ */
{
	printf("##### test-features 2 #####\n");
	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:|";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:|";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:|";
	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	path_alias_set(p1, 0);
	path_alias_set(p2, 1);
	path_alias_set(p3, 2);

	struct timespec now;
	timespec_fromdouble(FEATCALC_HISTORY*2, &now);
	struct opts *opts = malloc(sizeof(struct opts));
	opts->iface = NULL;
	opts->dstcnt = 1;
	opts->dstlist = malloc(sizeof(uint32_t));
	inet_pton(AF_INET, "11.11.11.11", opts->dstlist);
	opts->probing_budget = 10.0;
	opts->min_probe_period = 500.0;
	opts->max_probe_period = 5.0;
	opts->nn4_fn = NULL;
	opts->nn4_prediction_horizon = FEATCALC_HISTORY;
	opts->paristr_path = NULL;
	opts->remaprt_path = NULL;
	opts->newpath_post = NULL;
	opts->output_dir = NULL;
	struct featcalc *a = featcalc_create(opts, now);
	opts_destroy(opts);

	featcalc_update(a, now, p1);
	timespec_fromdouble(FEATCALC_HISTORY*2+1, &now);
	featcalc_update(a, now, p2);
	timespec_fromdouble(FEATCALC_HISTORY*2+2, &now);
	featcalc_update(a, now, p3);
	timespec_fromdouble(FEATCALC_HISTORY*2+3, &now);
	featcalc_update(a, now, p1);
	timespec_fromdouble(FEATCALC_HISTORY*2+4, &now);
	featcalc_update(a, now, p2);
	timespec_fromdouble(FEATCALC_HISTORY*2+5, &now);
	featcalc_update(a, now, p3);

	double prev, age;
	int nchanges, ninstances;
	featcalc_features(a, now, p3, &age, &prev, &nchanges, &ninstances);
	if(prev != 1.0/FEATCALC_HISTORY)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 0.0)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 6) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 1) printf("%s:%d: fail\n", __FILE__, __LINE__);

	featcalc_update(a, now, p1);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 2.0/FEATCALC_HISTORY)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 0.0)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 7) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 2) printf("%s:%d: fail\n", __FILE__, __LINE__);

	timespec_fromdouble(FEATCALC_HISTORY*2+6, &now);
	featcalc_features(a, now, p1, &age, &prev, &nchanges, &ninstances);
	if(prev != 3.0/FEATCALC_HISTORY)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(age != 1.0)
		printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(nchanges != 7) printf("%s:%d: fail\n", __FILE__, __LINE__);
	if(ninstances != 2) printf("%s:%d: fail\n", __FILE__, __LINE__);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	featcalc_destroy(a);
} /* }}} */


