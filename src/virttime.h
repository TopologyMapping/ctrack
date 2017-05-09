#ifndef __VIRTTIME_H__
#define __VIRTTIME_H__

#include "dtrack.h"

void vt_set_dtrack(struct dtrack *dt);
int vt_clock_gettime(clockid_t clk, struct timespec *ts);
int vt_nanosleep(const struct timespec *req, struct timespec *rem);

#endif

