#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "src/timespec.h"
#include "src/prevcalc.h"
#include "src/log.h"

void test1(void);

int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "test-pac.log", 1, 1024*1024*16);
	srand48(time(NULL));

	test1();

	log_destroy();
	exit(EXIT_SUCCESS);
}

void test1(void)
{
	int data[18][5] = {
			{100, 0, 0, 0, 0},
			{101, 0, 1, 0, 0},
			{102, 0, 2, 0, 0},
			{110, 0, 10, 0, 0},
			{111, 0, 10, 0, 0},
			{120, 0, 10, 0, 0},
			{121, 1, 10, 0, 0},
			{122, 2, 9, 1, 0},
			{123, 0, 8, 1, 1},
			{124, 1, 8, 1, 1},
			{125, 2, 7, 2, 1},
			{126, 0, 6, 2, 2},
			{127, 1, 6, 2, 2},
			{128, 2, 5, 3, 2},
			{129, 0, 4, 3, 3},
			{130, 0, 4, 3, 3},
			{130, 1, 4, 3, 3},
			{140, 1, 0, 10, 0}
		};
		
	struct timespec size, tstamp;
	timespec_fromdouble(10.0, &size);
	struct prevcalc *pac = prevcalc_create(size);

	for(int i = 0; i < 18; i++) {
		printf("##### test-pac %d #####\n", i+1);
		int test[5];
		memcpy(test, data[i], 5*sizeof(int));
		timespec_fromdouble((double)test[0], &tstamp);
		prevcalc_update(pac, tstamp, test[1]);
		for(int j = 0; j < 3; j++) {
			double prev = prevcalc_prevalence(pac, j);
			if(fabs(prev - (double)(test[j+2])/10.0) > 1e-6) {
				printf("%s:%d:%s: fail\n", __FILE__,
						__LINE__, __func__);
			}
		}
	}

	prevcalc_destroy(pac);
}
