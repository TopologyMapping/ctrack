#ifndef __ALLOC_H__
#define __ALLOC_H__

#include <time.h>
#include "opts.h"
#include "path.h"

struct alloc;

struct alloc * alloc_create(const struct opts *opts, struct timespec tstamp);
void alloc_destroy(struct alloc *alloc);

/* this function allocates arrays *dsts and *rates for the caller, which
 * should be freed by the caller. */
void alloc_update_rates(struct alloc *a, struct timespec tstamp,
		struct pavl_map *dst2path, uint32_t **dsts, double **rates);

/* this must be called whenever there's a path change */
void alloc_update_path(struct alloc *a, struct timespec tstamp, 
		const struct path *p);

#endif
