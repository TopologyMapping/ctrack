#include <stdlib.h>
#include <assert.h>

#include "dlist.h"
#include "timespec.h"
#include "log.h"
#include "sw.h"

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct sw {
	struct timespec size;
	struct timespec total_time;
	struct timespec start_time;
	struct timespec end_time;
	struct dlist *window;
	sw_del_cb cb;
	sw_data_cmp cmp;
	void *fndata;
};

struct sw_trav {
	struct dnode *curr;
	const struct sw *sw;
};

static struct sw_entry * sw_entry_create(struct timespec tstamp, void *data);
static void sw_entry_destroy(struct sw_entry *swe);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct sw * sw_create(struct timespec size, sw_del_cb cb, /* {{{ */
		sw_data_cmp cmp, void *fndata)
{
	struct sw *sw = malloc(sizeof(struct sw));
	if(!sw) logea(__FILE__, __LINE__, NULL);
	sw->size = size;
	timespec_fromdouble(0.0, &sw->total_time);
	timespec_fromdouble(0.0, &sw->start_time);
	timespec_fromdouble(0.0, &sw->end_time);
	sw->window = dlist_create();
	if(!sw->window) logea(__FILE__, __LINE__, "dlist_create failed");
	sw->cb = cb;
	sw->cmp = cmp;
	sw->fndata = fndata;
	return sw;
} /* }}} */

void sw_destroy(struct sw *sw) { /* {{{ */
	for(struct sw_entry *swe = dlist_pop_left(sw->window); swe;
			swe = dlist_pop_left(sw->window)) {
		if(sw->cb) sw->cb(swe->tstamp, swe->data, sw->fndata);
		sw_entry_destroy(swe);
	}
	assert(dlist_empty(sw->window));
	dlist_destroy(sw->window, NULL);
	free(sw);
} /* }}} */

void sw_push_right(struct sw *sw, struct timespec tstamp, /* {{{ */
		void *data)
{
	assert(dlist_empty(sw->window) ||
			timespec_cmp(sw->start_time, tstamp) <= 0);

	if(!timespec_is_zero(sw->start_time)) {
		struct timespec diff;
		timespec_sub(tstamp, sw->start_time, &diff);
		timespec_add(sw->total_time, diff, &sw->total_time);
	}
	sw->start_time = tstamp;
	timespec_sub(sw->start_time, sw->size, &sw->end_time);

	if(sw->cmp && sw->window->count >= 2) {
		struct sw_entry *e2 = dlist_get_index(sw->window, -2);
		struct sw_entry *e1 = dlist_get_index(sw->window, -1);
		if(!(sw->cmp(e1->data, e2->data, sw->fndata))) {
			dlist_pop_right(sw->window);
			if(sw->cb) sw->cb(e1->tstamp, e1->data, sw->fndata);
			sw_entry_destroy(e1);
		}
	}

	{
		struct sw_entry *swe = sw_entry_create(tstamp, data);
		if(!swe) logea(__FILE__, __LINE__, "sw_entry_create failed");
		dlist_push_right(sw->window, swe);
	}

	do {
		struct sw_entry *swe = sw->window->head->data;
		if(timespec_cmp(sw->end_time, swe->tstamp) < 0) break;
		swe = dlist_pop_left(sw->window);
		if(sw->cb) {
			sw->cb(swe->tstamp, swe->data, sw->fndata);
		}
		sw_entry_destroy(swe);
	} while(1);
} /* }}} */

struct sw_entry * sw_get_index(const struct sw *sw, int idx) /* {{{ */
{
	return dlist_get_index(sw->window, idx);
} /* }}} */

struct timespec sw_size(const struct sw *sw) { return sw->size; }
struct timespec sw_start_time(const struct sw *sw) { return sw->start_time; }
struct timespec sw_end_time(const struct sw *sw) { return sw->end_time; }
struct timespec sw_tail(const struct sw *sw) /* {{{ */
{
	if(dlist_empty(sw->window)) return sw->size;
	struct sw_entry *swe = sw->window->head->data;
	struct timespec tail;
	timespec_sub(swe->tstamp, sw->end_time, &tail);
	return tail;
} /* }}} */

struct sw_trav * sw_trav_create(const struct sw *sw) /* {{{ */
{
	struct sw_trav *trav = malloc(sizeof(struct sw_trav));
	if(!trav) logea(__FILE__, __LINE__, NULL);
	trav->curr = sw->window->head;
	trav->sw = sw;
	return trav;
} /* }}} */

void sw_trav_destroy(struct sw_trav *trav) /* {{{ */
{
	free(trav);
} /* }}} */

struct sw_entry * sw_trav_next(struct sw_trav *trav) /* {{{ */
{
	if(!trav->curr) return NULL;
	struct sw_entry *next = trav->curr->data;
	trav->curr = trav->curr->next;
	return next;
} /* }}} */

/*****************************************************************************
 * sw_entry implementations
 ****************************************************************************/
static struct sw_entry * sw_entry_create(struct timespec tstamp, /* {{{ */
		void *data)
{
	struct sw_entry *swe = malloc(sizeof(struct sw_entry));
	if(!swe) logea(__FILE__, __LINE__, NULL);
	swe->tstamp = tstamp;
	swe->data = data;
	return swe;
} /* }}} */

static void sw_entry_destroy(struct sw_entry *swe) /* {{{ */
{
	free(swe);
} /* }}} */
