#ifndef __RMPCOST_H__
#define __RMPCOST_H__

#include <time.h>

struct rmpcost;

struct rmpdata {
	struct timespec start;
	struct timespec end;
	int nprobes;
	double rate;
};

struct rmpcost * rmpcost_create(struct timespec avgperiod);
void rmpcost_destroy(struct rmpcost *rc);

double rmpcost_rate(struct rmpcost *rc);
void rmpcost_add(struct rmpcost *rc, const struct rmpdata *data);

#endif
