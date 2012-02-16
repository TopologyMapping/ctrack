#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <search.h>
#include <assert.h>

#include "nn4.h"
#include "log.h"
#include "opts.h"

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct nn4 {
	struct mvec *mvec;
	double horizon;
};

static int nn4_ndims = 4;
static int nn4_dsizes[] = {6, 8, 10, 6}; /* age, prev, nchanges, ninstances */
static double nn4_parts_age[] = { 0, 180, 420, 1440, 4500, 23400 };
static double nn4_parts_prev[] = { 0, 6.9e-05, 0.02147, 0.083079, 0.186875,
		0.347778, 0.598808, 0.953102 };
static double nn4_parts_nchanges[] = { 0, 1, 2, 3, 5, 8, 16, 34, 55, 76 };
static double nn4_parts_ninstances[] = { 0, 1, 2, 4, 9, 16 };

struct mvec {
	double **dparts;
	int *dsizes;
	int *dskip;
	int ndims;
	int length;
	double *data;
};
static struct mvec * mvec_create(int ndims, const int *dsizes,
		const double **dparts);
static void mvec_destroy(struct mvec *mvec);
static int mvec_load_file(struct mvec *mvec, const char *filename);
static int mvec_idx_feat(const struct mvec *mvec, const double *feat);
static int mvec_idx_pos(const struct mvec *mvec, const int *pos);
static int mvec_cmp(const void *v1, const void *v2);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct nn4 * nn4_create(const struct opts *opts) /* {{{ */
{
	struct nn4 *nn4 = malloc(sizeof(struct nn4));
	if(!nn4) logea(__FILE__, __LINE__, NULL);
	nn4->horizon = opts->nn4_prediction_horizon;

	double **dparts = malloc(nn4_ndims*sizeof(double *));
	if(!dparts) logea(__FILE__, __LINE__, NULL);
	dparts[0] = nn4_parts_age;
	dparts[1] = nn4_parts_prev;
	dparts[2] = nn4_parts_nchanges;
	dparts[3] = nn4_parts_ninstances;

	nn4->mvec = mvec_create(nn4_ndims, nn4_dsizes, (const double **)dparts);
	if(!nn4->mvec) goto out;
	if(mvec_load_file(nn4->mvec, opts->nn4_fn)) goto out_mvec;

	free(dparts);

	return nn4;

	out_mvec:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	mvec_destroy(nn4->mvec);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(dparts);
	free(nn4);
	return NULL;
} /* }}} */

void nn4_destroy(struct nn4 *nn4) /* {{{ */
{
	mvec_destroy(nn4->mvec);
	free(nn4);
} /* }}} */

double nn4_predict(struct nn4 *nn4, double age, double prev, /* {{{ */
		int nchanges, int ninstances)
{
	double pos[4] = { age, prev, nchanges, ninstances };
	int idx = mvec_idx_feat(nn4->mvec, pos);
	double pred = nn4->mvec->data[idx];
	/* logd(LOG_EXTRA, "%s: feats %g %g %d %d idx %d pred %g\n",
		__func__, age, prev, nchanges, ninstances, idx, pred); */
	return pred;
} /* }}} */

double nn4_horizon(const struct nn4 *nn4) /* {{{ */
{
	return nn4->horizon;
} /* }}} */


/*****************************************************************************
 * static implementations
 ****************************************************************************/
static struct mvec *mvec_create(int ndims, const int *dsizes, /* {{{ */
		const double **dparts)
{
	struct mvec *mvec = malloc(sizeof(struct mvec));
	if(!mvec) logea(__FILE__, __LINE__, NULL);

	mvec->ndims = ndims;

	mvec->dsizes = malloc(ndims * sizeof(int));
	if(!mvec->dsizes) logea(__FILE__, __LINE__, NULL);
	memcpy(mvec->dsizes, dsizes, ndims * sizeof(int));

	mvec->dskip = malloc(ndims * sizeof(int));
	if(!mvec->dskip) logea(__FILE__, __LINE__, NULL);

	mvec->dparts = malloc(ndims * sizeof(double *));
	if(!mvec->dparts) logea(__FILE__, __LINE__, NULL);
	mvec->dskip[ndims-1] = 1;
	for(int i = ndims - 1; i > 0; i--) {
		mvec->dskip[i-1] = mvec->dskip[i] * dsizes[i];
	}
	mvec->length = mvec->dskip[0] * dsizes[0];
	mvec->data = malloc(mvec->length*sizeof(double));
	if(!mvec->data) logea(__FILE__, __LINE__, NULL);

	for(int i = 0; i < ndims; i++) {
		mvec->dparts[i] = malloc(dsizes[i] * sizeof(double));
		if(!mvec->dparts[i]) logea(__FILE__, __LINE__, NULL);
		memcpy(mvec->dparts[i], dparts[i], dsizes[i] * sizeof(double));
		qsort(mvec->dparts[i], dsizes[i], sizeof(double), mvec_cmp);
	}

	return mvec;
} /* }}} */

static void mvec_destroy(struct mvec *mvec) /* {{{ */
{
	free(mvec->dsizes);
	free(mvec->dskip);
	free(mvec->data);
	for(int i = 0; i < mvec->ndims; i++) free(mvec->dparts[i]);
	free(mvec->dparts);
	free(mvec);
} /* }}} */

static int mvec_load_file(struct mvec *mvec, const char *filename) /* {{{ */
{
	char line[4096];
	FILE *fd = fopen(filename, "r");
	if(!fd) goto out;

	double global_accum = 0;
	long long global_count = 0;

	while(fgets(line, 4096, fd)) {
		if(line[0] == '#') continue;
		double accum;
		long long count;
		int pos[4];
		if(6 != sscanf(line, "%lf %lld %d %d %d %d\n", &accum, &count,
				&pos[0], &pos[1], &pos[2], &pos[3])) {
			logd(LOG_DEBUG, "%s: parsing error.\n", __func__);
			logd(LOG_DEBUG, "line: %s\n", line);
			goto out_fd;
		}
		int idx = mvec_idx_pos(mvec, pos);
		mvec->data[idx] = count ? accum/count : 0.0;
		if(count > 10 && accum > 0) {
			global_accum += accum;
			global_count += count;
		}
	}

	fclose(fd);

	/* some positions in mvec have no data. we compute an average over
	 * all observations: */
	for(int i = 0; i < mvec->length; i++) {
		if(mvec->data[i] == 0) {
			mvec->data[i] = global_accum/global_count;
		}
	}

	return 0;

	out_fd:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	fclose(fd);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	return -1;
} /* }}}*/

static int mvec_idx_feat(const struct mvec *mvec, const double *feat) /* {{{ */
{
	int i, j;
	int idx = 0;
	for(i = 0; i < mvec->ndims; i++) {
		/* why, god, why is search.h so useless? */
		for(j = 0; j < mvec->dsizes[i]-1 &&
				feat[i] >= mvec->dparts[i][j+1]; j++);
		idx += j * mvec->dskip[i];
	}
	return idx;
} /* }}} */

static int mvec_idx_pos(const struct mvec *mvec, const int *pos) /* {{{ */
{
	int idx = 0;
	for(int i = 0; i < mvec->ndims; i++) {
		idx += pos[i] * mvec->dskip[i];
	}
	return idx;
} /* }}} */

static int mvec_cmp(const void *v1, const void *v2) /* {{{ */
{
	double d1 = *(double *)v1;
	double d2 = *(double *)v2;
	return (d1 > d2) - (d1 < d2);
} /* }}} */
