#ifndef __SW_H__
#define __SW_H__

#include <time.h>

typedef void (*sw_del_cb)(struct timespec tstamp, void *data, void *user_data);
typedef int (*sw_data_cmp)(const void *d1, const void *d2, void *user_data);

struct sw;
struct sw_trav;
struct sw_entry {
	struct timespec tstamp;
	void *data;
};

/* the [delete_cb] function is called whenever an item is removed from the
 * sliding window, i.e., when an item is older than [size]. the [data_cmp] is
 * used to compare two items in the sliding window to check whether new entries
 * need to be added or not. [user_data] is passed to the [delete_cb] and
 * [data_cmp] functions. */
struct sw * sw_create(struct timespec size, sw_del_cb delete_cb,
		sw_data_cmp data_cmp, void *user_data);
void sw_destroy(struct sw *sw);

/* this function adds [data] to the sliding window, making [tstamp] the sliding
 * window's current time. this may result in multiple calls to the [delete_cb]
 * function passed as parameter to [sw_create].
 *
 * if you add data items to the window multiple times, the [data_cmp] function
 * is used to ensure that each data item appears only once. the only exception
 * is the newest data item, which may appear twice: first to mark when it was
 * added to the window and second to mark the window's current time. */
void sw_push_right(struct sw *sw, struct timespec tstamp, void *data);

/* this function returns the [sw_entry] at index [idx]. setting [idx = 0]
 * returns the oldest entry in the sliding window. [idx] can be negative, and
 * setting [idx = -1] returns the newest entry in the sliding window. */
struct sw_entry * sw_get_index(const struct sw *sw, int idx);

/* the window's size */
struct timespec sw_size(const struct sw *sw);
/* the time of the windows' newest entry. */
struct timespec sw_start_time(const struct sw *sw);
/* the window's end time, i.e., [sw_start_time] - [sw_size]. */
struct timespec sw_end_time(const struct sw *sw);
/* the amount of time between the last entry in the window and [sw_end_time]. */
struct timespec sw_tail(const struct sw *sw);

struct sw_trav * sw_trav_create(const struct sw *sw);
void sw_trav_destroy(struct sw_trav *trav);
struct sw_entry * sw_trav_next(struct sw_trav *trav);

#endif
