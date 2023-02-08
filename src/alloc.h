#ifndef __ALLOC_H__
#define __ALLOC_H__

#include <time.h>
#include "opts.h"
#include "path.h"

struct alloc;

struct alloc * alloc_create(const struct opts *opts, 
	struct timespec tstamp, struct dtrack *dt);
void alloc_destroy(struct alloc *alloc);

/* this must be called whenever there's a path change */
void alloc_update_path(struct alloc *a, struct timespec tstamp, 
		const struct path *p);

/* thread to optimize dtrack */
void * alloc_thread(void * vtrack);
void alloc_submit_update_request(struct alloc *a);

#endif
