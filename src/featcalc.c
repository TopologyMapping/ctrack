#include <stdlib.h>
#include <inttypes.h>
#include <assert.h>

#ifdef __FreeBSD__
        #include <sys/time.h>
#else
        #include <time.h>
#endif

#include "map.h"
#include "prevcalc.h"
#include "timespec.h"
#include "log.h"
#include "sw.h"
#include "featcalc.h"

/*****************************************************************************
 * static declaration
 ****************************************************************************/
struct featcalc {
	int history_size;
	struct pavl_map *dst2info;
};

static void featcalc_dst2info_free(void *vdst, void *vinfo, void *data);

struct dstinfo {
	uint32_t dst;
	int alias;
	struct timespec tstamp;
	struct prevcalc *pac;
	struct sw *changes;
};
static struct dstinfo * dstinfo_create(int history, uint32_t dst,
		struct timespec tstamp);
static void dstinfo_destroy(struct dstinfo *info);

struct change {
	int is_change;
	int alias;
};
static struct change * change_create(int is_change, int alias);
static void change_destroy(struct change *change);
static void change_destroy_sw(struct timespec tstamp,
		void *data, void *dummy);
static int change_cmp_alias(const void *vch1, const void *vch2, void *dummy);


/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct featcalc * featcalc_create(const struct opts *opts, /* {{{ */
		struct timespec now)
{
	struct featcalc *fc = malloc(sizeof(struct featcalc));
	if(!fc) logea(__FILE__, __LINE__, NULL);

	fc->history_size = opts->nn4_prediction_horizon;
	fc->dst2info = map_create(map_cmp_uint32, NULL, NULL);
	if(!fc->dst2info) logea(__FILE__, __LINE__, "map_create failed");
	for(int i = 0; i < opts->dstcnt; i++) {
		struct dstinfo *info = dstinfo_create(fc->history_size,
				opts->dstlist[i], now);
		map_assert_insert(fc->dst2info, &info->dst, info);
	}

	return fc;
} /* }}} */

void featcalc_destroy(struct featcalc *fc) /* {{{ */
{
	map_destroy(fc->dst2info, featcalc_dst2info_free);
	free(fc);
} /* }}} */

void featcalc_features(struct featcalc *f, struct timespec now, /* {{{ */
		const struct path *p,
		double *age, double *prev, int *nchanges, int *ninstances)
{
	uint32_t dst = path_dst(p);
	struct dstinfo *i = map_find(f->dst2info, &dst, NULL);
	if(!i) logea(__FILE__, __LINE__, "bug: no features for untracked dst");

	struct sw_entry *swe = sw_get_index(i->changes, -1);
	assert(i->alias == path_alias(p));
	assert(((struct change *)(swe->data))->alias == path_alias(p));
	struct change *change = change_create(0, path_alias(p));
	sw_push_right(i->changes, now, change);

	*nchanges = 0;
	*ninstances = 0;
	struct sw_trav *trav = sw_trav_create(i->changes);
	for(swe = sw_trav_next(trav); swe; swe = sw_trav_next(trav)) {
		struct change *change = swe->data;
		/* the sliding window can keep multiple entries for the same 
		 * path alias. here we ignore all timekeeping entries and
		 * consider only entries corresponding to path changes. */
		if(!change->is_change) continue;
		(*nchanges)++; 
		if(change->alias == path_alias(p)) (*ninstances)++;
	}
	sw_trav_destroy(trav);
	assert(nchanges >= 0);
	if(*ninstances > 0) (*ninstances)--; /* discounting current path */

	prevcalc_update(i->pac, now, -1);
	*prev = prevcalc_prevalence(i->pac, path_alias(p));
	*prev = (*prev < 0) ? 0 : *prev; /* may be 1e-7 */

	struct timespec agestamp;
	timespec_sub(now, i->tstamp, &agestamp);
	*age = timespec_todouble(agestamp);
} /* }}} */

void featcalc_update(struct featcalc *fc, struct timespec now, /* {{{ */
		const struct path *p)
{
	uint32_t dst = path_dst(p);
	struct dstinfo *i = map_find(fc->dst2info, &dst, NULL);
	if(!i) logea(__FILE__, __LINE__, "bug: updating untracked dst");

	if(i->alias == path_alias(p)) return;

	i->alias = path_alias(p);
	i->tstamp = now;
	prevcalc_update(i->pac, now, path_alias(p));
	struct change *change = change_create(1, path_alias(p));
	if(!change) logea(__FILE__, __LINE__, "change_create failed");
	sw_push_right(i->changes, now, change);
} /* }}} */

static void featcalc_dst2info_free(void *vdst, void *vinfo, /* {{{ */
		void *data) {
	struct dstinfo *info = (struct dstinfo *)vinfo;
	assert(vdst == &info->dst);
	dstinfo_destroy(info);
} /* }}} */


/*****************************************************************************
 * static implementations
 ****************************************************************************/
static struct dstinfo * dstinfo_create(int history, uint32_t dst, /* {{{ */
		struct timespec tstamp)
{
	struct timespec size = { history , 0 };
	struct dstinfo *info = malloc(sizeof(struct dstinfo));
	if(!info) logea(__FILE__, __LINE__, NULL);
	info->dst = dst;
	info->alias = -1; /* force initialization */
	info->tstamp = tstamp;
	info->pac = prevcalc_create(size);
	info->changes = sw_create(size, change_destroy_sw,
			change_cmp_alias, NULL);
	return info;
} /* }}} */

static void dstinfo_destroy(struct dstinfo *info) /* {{{ */
{
	prevcalc_destroy(info->pac);
	sw_destroy(info->changes);
	free(info);
} /* }}} */

static struct change * change_create(int is_change, int alias) /* {{{ */
{
	struct change *change = malloc(sizeof(struct change));
	if(!change) logea(__FILE__, __LINE__, NULL);
	change->is_change = is_change;
	change->alias = alias;
	return change;
} /* }}} */

static void change_destroy(struct change *change) /* {{{ */
{
	free(change);
} /* }}} */

static void change_destroy_sw(struct timespec tstamp, /* {{{ */
		void *data, void *dummy)
{
	struct change *ch = (struct change *)data;
	change_destroy(ch);
} /* }}} */

static int change_cmp_alias(const void *vch1, const void *vch2, /* {{{ */
		void *dummy)
{
	struct change *c1 = (struct change *)vch1;
	struct change *c2 = (struct change *)vch2;
	return (c1->alias > c2->alias) - (c1->alias < c2->alias);
} /* }}} */
