#include <stdlib.h>
#include <assert.h>

#include "timespec.h"
#include "sw.h"
#include "map.h"
#include "log.h"

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct prevcalc {
	struct sw *sw;
	struct pavl_map *alias2accum;
	int last_alias_removed;
};

static void prevcalc_bootstrap_sw(struct prevcalc *pac, struct timespec tstamp);

static double * prevcalc_alias2accum_init(struct prevcalc *pac, int alias);
static void prevcalc_alias2accum_free(void *alias, void *accum, void *data);
static int prevcalc_cmp_int(const void *d1, const void *d2, void *dummy);


/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct prevcalc * prevcalc_create(struct timespec win_size) /* {{{ */
{
	struct prevcalc *pac = malloc(sizeof(struct prevcalc));
	if(!pac) logea(__FILE__, __LINE__, NULL);
	pac->sw = sw_create(win_size, NULL, prevcalc_cmp_int, NULL);	
	pac->alias2accum = map_create(map_cmp_int, NULL, NULL);
	pac->last_alias_removed = -1;
	return pac;
} /* }}} */

void prevcalc_destroy(struct prevcalc *pac) /* {{{ */
{
	sw_destroy(pac->sw);
	map_destroy(pac->alias2accum, prevcalc_alias2accum_free);
	free(pac);
} /* }}} */

void prevcalc_update(struct prevcalc *pac, struct timespec tstamp, /* {{{ */
		int alias)
{
	assert(timespec_is_zero(sw_start_time(pac->sw)) ||
			timespec_cmp(sw_start_time(pac->sw), tstamp) <= 0);
	prevcalc_bootstrap_sw(pac, tstamp);

	struct sw_entry *swe = sw_get_index(pac->sw, -1);
	int inc_alias = (int)(intptr_t)swe->data;
	int dec_alias = pac->last_alias_removed;
	if(alias == -1) alias = inc_alias;

	while(timespec_cmp(sw_start_time(pac->sw), tstamp) < 0) {
		struct timespec togo, step, nstart;
		timespec_sub(tstamp, sw_start_time(pac->sw), &togo);
		step = sw_tail(pac->sw);
		int update_dec_alias = 1;
		if(timespec_cmp(togo, step) < 0) {
			step = togo;
			update_dec_alias = 0;
		}

		double *accum = map_find(pac->alias2accum, &inc_alias, NULL);
		if(!accum) accum = prevcalc_alias2accum_init(pac, inc_alias);
		*accum += timespec_todouble(step);
		accum = map_find(pac->alias2accum, &dec_alias, NULL);
		assert(accum);
		*accum -= timespec_todouble(step);

		if(update_dec_alias) {
			swe = sw_get_index(pac->sw, 0);
			dec_alias = (int)(intptr_t)swe->data;
			pac->last_alias_removed = dec_alias;
		}

		timespec_add(sw_start_time(pac->sw), step, &nstart);
		sw_push_right(pac->sw, nstart, (void *)(intptr_t)inc_alias);
	}
	assert(timespec_cmp(tstamp, sw_start_time(pac->sw)) == 0);
	swe = sw_get_index(pac->sw, -1);
	swe->data = (void *)(intptr_t)alias;
} /* }}} */

double prevcalc_prevalence(struct prevcalc *pac, int alias) /* {{{ */
{
	double *accum = map_find(pac->alias2accum, &alias, NULL);
	if(!accum) return 0.0;
	return *accum/timespec_todouble(sw_size(pac->sw));
} /* }}} */


/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void prevcalc_bootstrap_sw(struct prevcalc *pac, /* {{{ */
		struct timespec tstamp)
{
	if(!timespec_is_zero(sw_start_time(pac->sw))) return;
	struct timespec aux;
	timespec_sub(tstamp, sw_size(pac->sw), &aux);
	sw_push_right(pac->sw, aux, (void *)(intptr_t)(-1));
	double *accum = prevcalc_alias2accum_init(pac, -1);
	*accum = timespec_todouble(sw_size(pac->sw));
} /* }}} */

static double * prevcalc_alias2accum_init(struct prevcalc *pac, /* {{{ */
		int alias)
{
	int *aliasptr = malloc(sizeof(int));
	if(!aliasptr) logea(__FILE__, __LINE__, NULL);
	double *accum = malloc(sizeof(double));
	if(!accum) logea(__FILE__, __LINE__, NULL);
	*aliasptr = alias;
	*accum = 0;
	map_assert_insert(pac->alias2accum, aliasptr, accum);
	return accum;
} /* }}} */

static void prevcalc_alias2accum_free(void *alias, void *accum, /* {{{ */
		void *data)
{
	free(alias);
	free(accum);
} /* }}} */

static int prevcalc_cmp_int(const void *d1, const void *d2, /* {{{ */
		void *dummy)
{
	int i1 = (int)(intptr_t)d1;
	int i2 = (int)(intptr_t)d2;
	return (i1 > i2) - (i1 < i2);
} /* }}} */
