#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <assert.h>
#include <time.h>

#include <sys/wait.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <pthread.h>

#include "log.h"
#include "confirm.h"
#include "prober.h"

#define PROBER_MAX_PARISTR_TRIES 3

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct prober_net {
	struct confirm *confirm;
	char *paristr_path;
	char *remaprt_path;
	uint16_t remaprt_icmpid;
	char *iface;
	int refcnt;
};

static void prober_destroy(struct prober *p);

/* uses the confirm module to send a probe to a given [dst], [ttl], using a
 * given [flowid]. when an answer is received (or when all retransmissions
 * timeout), the [probe_cb] callback is called. */
static void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl,
		uint8_t flowid);

/* this runs paristr or remaprt towards [req->dst]. when they finish the
 * [p->trace_cb] callback will be called. */
static void prober_remap(struct prober *p, const struct probereq *req);

/* this function duplicates timestr */
static struct probereq * prober_request_create(int request, uint32_t dst,
		uint8_t ttl, const char *timestr, const char *hopstr);
static void prober_request_destroy(struct probereq *req);
static void prober_request_destroy_map(void *key, void *value, void *dummy);
static int prober_request_cmp_dst(const void *r1, const void *r2, void *dummy);

static void prober_probe_reply(struct confirm_query *q);
static void * prober_trace_thread(void *vdata);
static void * prober_remap_thread(void *vdata);
static char * prober_read_file(const char *fn, int *nprobes);

struct tracedata {
	struct prober *prober;
	int tool;
	char *cmdline;
	char *outfile;
	uint32_t dst;
	uint8_t ttl;
};

static struct tracedata * prober_tracedata_create(struct prober *p,
		int tool, const struct probereq *req);
static void prober_tracedata_destroy(struct tracedata *data);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct prober * prober_network_create(const struct opts *opts, /* {{{ */
		prober_probe_cb p, prober_signal_cb s, prober_trace_cb t,
		void *cb_data)
{
	struct prober *prober = malloc(sizeof(*prober));
	if(!prober) logea(__FILE__, __LINE__, NULL);

	prober->destroy = prober_destroy;
	prober->probe = prober_probe;
	prober->remap = prober_remap;
	prober->request_create = prober_request_create;
	prober->request_destroy = prober_request_destroy;
	prober->request_destroy_map = prober_request_destroy_map;
	prober->request_cmp_dst = prober_request_cmp_dst;

	prober->gettime = clock_gettime;
	prober->nanosleep = nanosleep;

	prober->probe_cb = p;
	prober->signal_cb = s;
	prober->trace_cb = t;
	prober->cb_data = cb_data;

	struct prober_net *pn = malloc(sizeof(*pn));
	if(!pn) logea(__FILE__, __LINE__, NULL);
	prober->prober_data = pn;

	pn->confirm = confirm_create(opts->iface, opts->icmpid);
	pn->paristr_path = strdup(opts->paristr_path);
	if(!pn->paristr_path) logea(__FILE__, __LINE__, NULL);
	if(opts->remaprt_path != NULL){
		pn->remaprt_path = strdup(opts->remaprt_path);
		if(!pn->remaprt_path) logea(__FILE__, __LINE__, NULL);
		pn->remaprt_icmpid = opts->icmpid + 1;
	}
	pn->iface = strdup(opts->iface);
	pn->refcnt = 0;

	return prober;
} /* }}} */

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void prober_destroy(struct prober *p) { /* {{{ */
	struct prober_net *pn = p->prober_data;
	if(pn->refcnt != 0) {
		logd(LOG_DEBUG, "%s: refcnt != 0\n", __func__);
		return;
	}
	confirm_destroy(pn->confirm);
	free(pn->paristr_path);
	free(pn->remaprt_path);
	free(pn->iface);
	free(pn);
	free(p);
} /* }}} */

static void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl, /* {{{ */
		uint8_t flowid)
{
	struct prober_net *pn = p->prober_data;
	struct confirm_query *q = confirm_query_create(dst, ttl, flowid);
	q->cb = prober_probe_reply;
	q->data = p;
	pn->refcnt++;
	confirm_query(pn->confirm, q);
} /* }}} */

static void prober_remap(struct prober *p, const struct probereq *req) /* {{{ */
{
	struct prober_net *pn = p->prober_data;
	struct tracedata *data;
	pthread_t tracer;
	if(PROBER_REMAP_REMAPRT & req->request) {
		data = prober_tracedata_create(p, PROBER_REMAP_REMAPRT, req);
		if(pthread_create(&tracer, NULL, prober_remap_thread, data)) {
			logea(__FILE__, __LINE__, NULL);
		}
		pn->refcnt++;
		if(pthread_detach(tracer)) logea(__FILE__, __LINE__, NULL);
	}
	if(PROBER_REMAP_PARISTR & req->request) {
		data = prober_tracedata_create(p, PROBER_REMAP_PARISTR, req);
		if(pthread_create(&tracer, NULL, prober_remap_thread, data)) {
			logea(__FILE__, __LINE__, NULL);
		}
		pn->refcnt++;
		if(pthread_detach(tracer)) logea(__FILE__, __LINE__, NULL);
	}
} /* }}} */

static void prober_probe_reply(struct confirm_query *q) /* {{{ */
{
	char dstaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char ipaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(q->dst), dstaddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &(q->ip), ipaddr, INET_ADDRSTRLEN);
	logd(LOG_EXTRA, "query dst %s ttl %d flowid %d -> %s\n", dstaddr,
			q->ttl, q->flowid, ipaddr);

	struct prober *p = (struct prober *)q->data;
	struct prober_net *pn = p->prober_data;
	p->probe_cb(q->dst, q->ttl, q->flowid, q->ip, p->cb_data);
	confirm_query_destroy(q);
	pn->refcnt--;
	return;
} /* }}} */

static void * prober_remap_thread(void *vdata) /* {{{ */
{
	struct tracedata *data = (struct tracedata *)vdata;
	char *buf = NULL;
	int nprobes = 0;

	logd(LOG_INFO, "%s starting remap\n", __func__);
	logd(LOG_INFO, "cmdline: %s\n", data->cmdline);

	for(int i = 0; i < PROBER_MAX_PARISTR_TRIES; i++) {
		int status = system(data->cmdline);
		if((status == -1) || (!WIFEXITED(status)) ||
				(WEXITSTATUS(status) != EXIT_SUCCESS)) {
			unlink(data->outfile);
			continue;
		}
		logd(LOG_INFO, "%s remap completed, try %d\n", __func__, i);
		buf = prober_read_file(data->outfile, &nprobes);
		if(buf) break;
	}

	if(!buf) {
		loge(LOG_FATAL, __FILE__, __LINE__);
		logd(LOG_DEBUG, "%s: no output\n", __func__);
		char addr[INET_ADDRSTRLEN] = "0.0.0.0";
		inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}

	struct prober *prober = data->prober;
	struct prober_net *pn = prober->prober_data;
	prober->trace_cb(buf, data->dst, data->tool, nprobes, prober->cb_data);

	logd(LOG_INFO, "%s finishing\n", __func__);
	pn->refcnt--;
	prober_tracedata_destroy(data);
	pthread_exit((void *)0);
} /* }}} */

static char * prober_read_file(const char *fn, int *nprobes)/*{{{*/
{
	int fd = open(fn, O_RDONLY);
	if(fd == -1) goto out;

	off_t size = lseek(fd, 0, SEEK_END);
	if(size <= 0) goto out_fdclose;
	if(-1 == lseek(fd, 0, SEEK_SET)) goto out_fdclose;

	char *buf = malloc(size+1);
	if(!buf) logea(__FILE__, __LINE__, NULL);
	buf[size] = '\0';
	if(size != read(fd, buf, size)) goto out_freebuf;

	char *token = strchr(buf, ' ');
	if(!token) goto out_freebuf;
	*token = '\0';
	token++;

	char *pathstr = malloc(size+1);
	if(!pathstr) logea(__FILE__, __LINE__, NULL);
	strncpy(pathstr, token, size);

	*nprobes = atoi(buf);
	free(buf);

	close(fd);
	unlink(fn);
	return pathstr;

	out_freebuf:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	free(buf);
	buf = NULL;
	out_fdclose:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	close(fd);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	unlink(fn);
	return NULL;
}/*}}}*/


/*****************************************************************************
 * probereq implementations
 ****************************************************************************/
static struct probereq * prober_request_create(int request, uint32_t dst, /*{{{*/
		uint8_t ttl, const char *timestr, const char *hopstr)
{
	struct probereq *req = malloc(sizeof(*req));
	if(!req) logea(__FILE__, __LINE__, NULL);
	req->request = request;
	req->pending = request;
	req->dst = dst;
	assert(ttl < 64);
	req->ttl = ttl;
	req->timestr = strdup(timestr);
	if(!req->timestr) logea(__FILE__, __LINE__, NULL);
	req->hopstr = NULL;
	if(hopstr) {
		assert(PROBER_REMAP_REMAPRT & request);
		req->hopstr = strdup(hopstr);
		if(!req->hopstr) logea(__FILE__, __LINE__, NULL);
	}
	req->data = NULL;
	return req;
}/*}}}*/

static void prober_request_destroy(struct probereq *req)/*{{{*/
{
	free(req->timestr);
	if(req->hopstr) free(req->hopstr);
	free(req);
}/*}}}*/

static void prober_request_destroy_map(void *key, void *value, void *dummy)/*{{{*/
{
	prober_request_destroy((struct probereq *)value);
}/*}}}*/

static int prober_request_cmp_dst(const void *vr1, const void *vr2, void *d)/*{{{*/
{
	struct probereq *r1 = (struct probereq *)vr1;
	struct probereq *r2 = (struct probereq *)vr2;
	return (r1->dst > r2->dst) - (r1->dst < r2->dst);
}/*}}}*/

/*****************************************************************************
 * tracedata implementations
 ****************************************************************************/
static struct tracedata * prober_tracedata_create( /*{{{*/
		struct prober *prober, int tool, const struct probereq *req)
{
	const int CMDLINE_LEN = 24000;
	struct prober_net *pn = prober->prober_data;
	struct tracedata *data = malloc(sizeof(*data));
	if(!data) logea(__FILE__, __LINE__, NULL);
	data->prober = prober;
	data->tool = tool;
	data->dst = req->dst;
	data->ttl = req->ttl;
	data->cmdline = NULL;
	data->outfile = malloc(CMDLINE_LEN);
	if(!data->outfile) logea(__FILE__, __LINE__, NULL);

	char *filefmt = "run.%s.%s.%s.out";
	char addr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(req->dst), addr, INET_ADDRSTRLEN);

	int chars;

	switch(tool) {
	case PROBER_REMAP_REMAPRT: {
		snprintf(data->outfile, CMDLINE_LEN, filefmt, "remaprt",
				req->timestr, addr);

		assert(req->hopstr != NULL);
		char *fmt = "%s -i %s -p '%s' -d %s -t %d -x %d "
				"-l remaprt.log.txt > %s";
		data->cmdline = malloc(CMDLINE_LEN);
		if(!data->cmdline) logea(__FILE__, __LINE__, NULL);
		chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
				pn->remaprt_path, pn->iface,
				req->hopstr, addr, req->ttl,
				pn->remaprt_icmpid, data->outfile);
		if(chars >= CMDLINE_LEN) logea(__FILE__, __LINE__, NULL);
		break;
	}
	case PROBER_REMAP_PARISTR: {
		snprintf(data->outfile, CMDLINE_LEN, filefmt, "paristr",
				req->timestr, addr);

		char *fmt = "%s -a exhaustive -n -p icmp %s > %s";
		data->cmdline = malloc(CMDLINE_LEN);
		if(!data->cmdline) logea(__FILE__, __LINE__, NULL);
		chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
				pn->paristr_path, addr, data->outfile);
		if(chars >= CMDLINE_LEN) logea(__FILE__, __LINE__, NULL);
		break;
	}
	default: {
		logea(__FILE__, __LINE__, NULL);
		break;
	}
	}

	assert(data->cmdline);
	return data;
} /* }}} */

static void prober_tracedata_destroy(struct tracedata *data)/*{{{*/
{
	free(data->cmdline);
	free(data->outfile);
	free(data);
}/*}}}*/
