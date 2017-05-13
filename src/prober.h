#ifndef __PROBER_H__
#define __PROBER_H__

#include <inttypes.h>
#include "opts.h"

#define PATH_STR_BUF 65535
#define PROBER_PARIS_RETRACE_TTL (-1)

/* the [path_str] parameter contains the textual output from paris-traceroute
 * and must be freed by the callback function. */
typedef void (*prober_trace_cb)(char *path_str, uint32_t dst, int ttl,
		int nprobes, void *user_data);

/* signal dtrack that the path to dst might have changed. */
typedef void (*prober_signal_cb)(uint32_t dst, void *user_data);

/* this function returns the result of a probe on a path to the caller.
 * [answer_ip] will be UINT32_MAX if there is no answer. */
typedef void (*prober_probe_cb)(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *user_data);

struct probereq {
	int request;
	int pending;
	uint32_t dst;
	uint8_t ttl;
	char *timestr;
	char *hopstr; /* remaproute specific */
	void *data; /* user data (never touched) */
};

struct prober {
	void (*destroy)(struct prober *p);

	void (*probe)(struct prober *p, uint32_t dst, uint8_t ttl,
			uint8_t flowid);
	void (*remap)(struct prober *p, const struct probereq *req);

	struct probereq * (*request_create)(int request, uint32_t dst,
			uint8_t ttl, const char *timestr, const char *hopstr);
	void (*request_destroy)(struct probereq *req);
	void (*request_destroy_map)(void *key, void *value, void *dummy);
	int (*request_cmp_dst)(const void *r1, const void *r2, void *dummy);

	int (*gettime)(clockid_t clk, struct timespec *ts);
	int (*nanosleep)(const struct timespec *req, struct timespec *rem);

	prober_probe_cb probe_cb;
	prober_signal_cb signal_cb;
	prober_trace_cb trace_cb;
	void *cb_data;

	void *prober_data;
};

enum remapper {
	PROBER_REMAP_REMAPRT = 1,
	PROBER_REMAP_PARISTR = 2
};

/* the network prober is a dtrack-oriented wrapper around
 * paris-traceroute and the confirm module.  [probe_cb] and
 * [trace_cb] get called with [user_data] when the confirmation
 * modules answers a probe request and when paris-traceroute
 * finishes running a trace request, respectively. */
struct prober * prober_network_create(const struct opts *opts,
		prober_probe_cb probe_cb, prober_signal_cb signal_cb,
		prober_trace_cb trace_cb, void *user_data);

/* the emulator prober uses paths from an external file (see opts
 * -E) as ground truth, and returns data from the file as DTrack
 *  requests measurements.  probe_cb, trace_cb, and user_data are as
 *  for the network prober (above). */
struct prober * prober_emulator_create(const struct opts *opts,
		prober_probe_cb probe_cb, prober_signal_cb signal_cb,
		prober_trace_cb trace_cb,
		void *user_data);

#endif
