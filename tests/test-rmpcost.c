#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "src/rmpcost.h"
#include "src/seq.h"
#include "src/log.h"

#define NTESTS 5
#define MAXDSTS 1000
#define NPROBES (MAXDSTS*100L)

int main(int argc, char **argv)
{
	int i, j;
	int exit_status = EXIT_SUCCESS;

	log_init(LOG_EXTRA, "test-rmpcost.log", 1, 1024*1024*16);

	srand48(time(NULL));

	struct timespec ts = {10, 0};

	struct rmpcost *rc = rmpcost_create(ts);

	for(i = 1; i <= 5; i++) {
		struct timespec start = {1000+i, 0};
		struct timespec end = {1001+i, 0};
		struct rmpdata dd;
		dd.start = start;
		dd.end = end;
		dd.nprobes = i;
		rmpcost_add(rc, &dd);
	}

	if(fabs(rmpcost_rate(rc) - (5+1)/2.0) > 0.001) {
		printf("wrong average rate.\n");
		exit_status = EXIT_FAILURE;
	}

	struct timespec start = {1000+i, 0};
	struct timespec end = {1001+i, 0};
	struct rmpdata dd;
	dd.start = start;
	dd.end = end;
	dd.nprobes = i;
	rmpcost_add(rc, &dd);

	if(fabs(rmpcost_rate(rc) - (5+1)/2.0) > 0.001) {
		printf("wrong average rate after removing from tail.\n");
		exit_status = EXIT_FAILURE;
	}

	rmpcost_destroy(rc);
	log_destroy();
	exit(exit_status);
}
