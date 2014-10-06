#ifndef __NN4_H__
#define __NN4_H__

#include "opts.h"

struct nn4;

struct nn4 * nn4_create(const struct opts *opts);
void nn4_destroy(struct nn4 *nn4);

double nn4_predict(struct nn4 *nn4, double age, double prevalence, int nchanges,
		int ninstances);

double nn4_horizon(const struct nn4 *nn4);

#endif
