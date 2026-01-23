#ifndef __PROBER_H__
#define __PROBER_H__

#include <inttypes.h>
#include "opts.h"

struct prober;

struct probereq {
	int request;
	int pending;
	uint32_t dst;
	uint8_t ttl;
	uint64_t routing_event_id;
	char *timestr;
	char *timestr_scamper;
	char *timestr_fastmda;
	char *timestr_remaprt;
	char *hopstr; /* remaproute specific */
	void *data; /* user data (never touched) */
};

enum remapper {
	PROBER_REMAP_REMAPRT = 1,
	PROBER_REMAP_SCAMPER = 2,
	PROBER_REMAP_FAST_MDA = 4,
	PROBER_FIRST_REMAP = 8
};

/* the [path_str] parameter contains the textual output from paris-traceroute
 * and must be freed by the callback function. */
typedef void (*prober_trace_cb)(char *path_str, uint32_t dst, int ttl,
		int nprobes, void *user_data, char* remap_time);

/* this function returns the result of a probe on a path to the caller.
 * [answer_ip] will be UINT32_MAX if there is no answer. */
typedef void (*prober_probe_cb)(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *user_data, char *triggertime, 
		uint64_t routing_event_id);

/* this function returns the result of a probe on a path to the caller.
 * [answer_ip] will be UINT32_MAX if there is no answer. */
typedef void (*prober_event_cb)(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *user_data, char *triggertime, 
		uint64_t routing_event_id);

/* a prober is a dtrack-oriented wrapper around paris-traceroute and the
 * confirm module. [device] should be the name of the interface used by the
 * confirmation module to send probes, e.g., eth0 (paris-traceroute picks its
 * interface independently). [probe_cb] and [trace_cb] get called with
 * [user_data] when the confirmation modules answers a probe request and when
 * paris-traceroute finishes running a trace request, respectively. */
struct prober * prober_create(const struct opts *opts, /* {{{ */
		prober_probe_cb p, prober_trace_cb t, prober_event_cb e, 
		void *cb_data);
void prober_destroy(struct prober *p);

/* uses the confirm module to send a probe to a given [dst], [ttl], using a
 * given [flowid]. when an answer is received (or when all retransmissions
 * timeout), the [probe_cb] callback is called. */
void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl, uint8_t flowid, 
		char *triggertime, uint64_t routing_event_id);

/* this runs scamper or remaprt towards [req->dst]. when they finish the
 * [p->trace_cb] callback will be called. */
void prober_remap(struct prober *p, const struct probereq *req);

/* this function duplicates timestr */
struct probereq * prober_request_create(int request, uint32_t dst, uint8_t ttl,
	const char *timestr, const char *hopstr);

void prober_request_destroy(struct probereq *req);
void prober_request_destroy_map(void *key, void *value, void *dummy);
int prober_request_cmp_dst(void *r1, void *r2, void *dummy);
#endif
