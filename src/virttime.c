#include <assert.h>
#include <time.h>

#include "virttime.h"

static struct dtrack *dtrack = NULL;

void vt_set_dtrack(struct dtrack *dt)
{
	assert(dtrack == NULL);
	dtrack = dt;
}

int vt_clock_gettime(clockid_t clk, struct timespec *ts)
{
	if(dtrack == NULL) {
		return clock_gettime(clk, ts);
	} else {
		return dtrack->prober->gettime(clk, ts);
	}
}

int vt_nanosleep(const struct timespec *req, struct timespec *rem)
{
	if(dtrack == NULL) {
		return nanosleep(req, rem);
	} else {
		return dtrack->prober->nanosleep(req, rem);
	}
}

