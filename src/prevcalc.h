#ifndef __PREVCALC_H__
#define __PREVCALC_H__

struct prevcalc;

/* prevcalc computes the prevalence (between 0 and 1) of a given path alias
 * (i.e., a path identifier) over the last [window_size] seconds. */
struct prevcalc * prevcalc_create(struct timespec window_size);
void prevcalc_destroy(struct prevcalc *pac);

/* this updates time to [tstamp] and sets [alias] as the new active path alias
 * after [tstamp]. if you want to update time to [tstamp] without changing the
 * current alias, set [alias = -1]. */
void prevcalc_update(struct prevcalc *pac, struct timespec tstamp, int alias);

/* prevalence of [alias], a double between [0, 1]. */
double prevcalc_prevalence(struct prevcalc *pac, int alias);

#endif
