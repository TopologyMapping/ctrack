/* Current OOB signals protocol specification.

 * DTrack will open a socket to the IP:PORT specified in the -Z
 * parameter.  Measured paths are pushed to the signal provider by
 * calling oobsig_update_path(), which just calls path_tostr(), and
 * sends the (null-separated) path string to the signal provider.
 * The signal handler will start a thread to recv() on the same
 * socket.  It receives null-separated destination IP addresses,
 * parses them, and calls signal_cb.
 *
 * The main idea behind the protocol is that DTrack sends out which
 * paths it has observed, and the signal handler computes which
 * destinations needs to be remapped.
 *
 * In the future, if we want DTrack to send confirmation probes to
 * check for potential changes, we can extend the protocol so the
 * signal handler also informs what it thinks the path has changed
 * to.
 *
 * TODO: The following are not implemented and left as future work:
 * Continued operation upon failure; reconnection in case the
 * connection gets broken; keep a backlog of updated paths in case
 * the connection is temporarily down.
 * */

#ifndef __OOBSIG_H__
#define __OOBSIG_H__

#include <pthread.h>
#include <stdint.h>

#include "opts.h"
#include "path.h"

struct oobsh {
	void (*signal_cb)(uint32_t dst, void *data);
	void *cb_data;

	int sock;
	pthread_t thread;
};

struct oobsh * oobsig_create(const struct opts *opts,
		void (*signal_cb)(uint32_t dst, void *data),
		void *cb_data);

void oobsig_destroy(struct oobsh *sh);

void oobsig_update_path(struct oobsh *sh, const struct path *p);

#endif
