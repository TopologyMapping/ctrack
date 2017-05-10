#include <stdlib.h>

#include "sw.h"
#include "timespec.h"
#include "log.h"
#include "rmpcost.h"

struct rmpcost {
	struct sw *sw;
	double average;
	unsigned nentries;
};

static void rmpcost_del_cb(struct timespec tstamp, void *vavg, void *vrc);



struct rmpcost * rmpcost_create(struct timespec avgperiod)/*{{{*/
{
	struct rmpcost *rc = malloc(sizeof(*rc));
	if(!rc) logea(__FILE__, __LINE__, NULL);
	rc->sw = sw_create(avgperiod, rmpcost_del_cb, NULL, rc);
	if(!rc->sw) logea(__FILE__, __LINE__, NULL);
	rc->average = 0.01;
	rc->nentries = 0;
	return rc;
}/*}}}*/

void rmpcost_destroy(struct rmpcost *rc)/*{{{*/
{
	sw_destroy(rc->sw);
	free(rc);
}/*}}}*/

double rmpcost_rate(struct rmpcost *rc) {/*{{{*/
	return rc->average;
}/*}}}*/

void rmpcost_add(struct rmpcost *rc, const struct rmpdata *data) /*{{{*/
{
	double *average = malloc(sizeof(*average));
	if(!average) logea(__FILE__, __LINE__, NULL);
	double duration = timespec_sub_double(data->end, data->start);
	duration = duration < 0.001 ? 0.001 : duration;
	*average = data->nprobes/duration;
	/* start times are not sorted, but end times are. */
	sw_push_right(rc->sw, data->end, average);
	rc->average = (rc->average*rc->nentries + *average) / (rc->nentries+1);
	rc->nentries += 1;
	logd(LOG_INFO, "%s avgcost: remap %.3f, global %.3f, %d entries\n",
			__func__, *average, rc->average, rc->nentries);
}/*}}}*/

void rmpcost_del_cb(struct timespec tstamp, void *vavg, void *vrc)/*{{{*/
{
	struct rmpcost *rc = (struct rmpcost *)vrc;
	double *average = (double *)vavg;
	if(rc->nentries == 1) {
		rc->average = 0.01;
		rc->nentries = 0;
	} else {
		rc->average -= *average / rc->nentries;
		rc->average *= (double)rc->nentries / (rc->nentries-1);
		rc->nentries -= 1;
	}
	logd(LOG_INFO, "%s avgcost: remap %.3f, global %.3f, %d entries\n",
			__func__, *average, rc->average, rc->nentries);
	free(average);
}/*}}}*/

