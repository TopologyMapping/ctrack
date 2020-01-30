#ifndef __FEATCALC_H__
#define __FEATCALC_H__

#ifdef __FreeBSD__
	#include <sys/time.h>
#else
	#include <time.h>
#endif

#include "opts.h"
#include "path.h"

struct featcalc;

struct featcalc * featcalc_create(const struct opts *opts, struct timespec now);
void featcalc_destroy(struct featcalc *alloc);

/* this function will get features for a given path. it will not work 
 * if [p] is different from the last [p] given in a call to featcalc_update.
 * in other words, use featcalc_update whenever there's a path change. then use
 * this function go get features at any point in time. note that this function
 * takes [now] into account before returning the feature values. */
void featcalc_features(struct featcalc *a, struct timespec now,
		const struct path *p,
		double *age, double *prev, int *nchanges, int *ninstances);

/* call featcalc_update whenever there's a path change */
void featcalc_update(struct featcalc *a, struct timespec now,
		const struct path *p);

#endif
