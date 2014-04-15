#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <assert.h>

#include <fcntl.h>
#include <arpa/inet.h>
#include <pthread.h>

#include "log.h"
#include "confirm.h"
#include "prober.h"

#define PROBER_MAX_PARISTR_TRIES 3
#define PATH_STR_BUF 65535

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct prober {
	prober_probe_cb probe_cb;
	prober_trace_cb trace_cb;
	void *cb_data;
	struct confirm *confirm;
	char *paristr_path;
	char *remaprt_path;
	char *iface;
	int refcnt;
};

struct trace_data {
	uint32_t dst;
	struct prober *prober;
	struct tm *tm;
	/* remap-specific: */
	char *hopstr;
	int ttl;
};

static void prober_probe_reply(struct confirm_query *q);
static void * prober_trace_thread(void *vdata);
static void * prober_remap_thread(void *vdata);
static char * prober_read_file(const char *fn);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct prober * prober_create(const struct opts *opts, /* {{{ */
		prober_probe_cb p, prober_trace_cb t, void *cb_data) {
	struct prober *prober = malloc(sizeof(struct prober));
	if(!prober) logea(__FILE__, __LINE__, NULL);
	prober->probe_cb = p;
	prober->trace_cb = t;
	prober->cb_data = cb_data;
	prober->confirm = confirm_create(opts->iface);
	prober->paristr_path = strdup(opts->paristr_path);
	prober->remaprt_path = strdup(opts->remaprt_path);
	prober->iface = strdup(opts->iface);

	if(!prober->paristr_path) logea(__FILE__, __LINE__, NULL);
	prober->refcnt = 0;
	return prober;
} /* }}} */

void prober_destroy(struct prober *p) { /* {{{ */
	if(p->refcnt != 0) {
		logd(LOG_DEBUG, "%s: refcnt != 0\n", __func__);
		return;
	}
	confirm_destroy(p->confirm);
	free(p->paristr_path);
	free(p->remaprt_path);
	free(p->iface);
	free(p);
} /* }}} */

void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl, /* {{{ */
		uint8_t flowid)
{
	struct confirm_query *q = confirm_query_create(dst, ttl, flowid);
	q->cb = prober_probe_reply;
	q->data = p;
	p->refcnt++;
	confirm_query(p->confirm, q);
} /* }}} */

void prober_trace(struct prober *p, uint32_t dst, /* {{{ */
		const struct tm *tm) {
	struct trace_data *vdata = malloc(sizeof(struct trace_data));
	if(!vdata) logea(__FILE__, __LINE__, NULL);
	vdata->dst = dst;
	vdata->ttl = -1;
	vdata->prober = p;

	vdata->tm =  malloc(sizeof(struct tm));
	memcpy(vdata->tm, tm, sizeof(struct tm));

	pthread_t tracer;
	if(pthread_create(&tracer, NULL, prober_trace_thread, vdata)) {
		goto free_vdata;
	}
	p->refcnt++;

	if(pthread_detach(tracer)) goto out;

	return;

	free_vdata:
	loge(LOG_FATAL, __FILE__, __LINE__);
	free(vdata->tm);
	free(vdata);
	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
} /* }}} */

void prober_remap(struct prober *p, uint32_t dst, int ttl, /* {{{ */
		const char *hopstr, const struct tm *tm) {
	struct trace_data *tdata = malloc(sizeof(struct trace_data));
	if(!tdata) logea(__FILE__, __LINE__, NULL);
	tdata->dst = dst;
	tdata->prober = p;

	tdata->tm = malloc(sizeof(struct tm));
	if(!tdata->tm) logea(__FILE__, __LINE__, NULL);
	memcpy(tdata->tm, tm, sizeof(struct tm));

	tdata->hopstr = strdup(hopstr);
	if(!tdata->hopstr) logea(__FILE__, __LINE__, NULL);

	tdata->ttl = ttl;

	pthread_t tracer;

	if(pthread_create(&tracer, NULL, prober_remap_thread, tdata)) {
		goto out_tdata;
	}
	p->refcnt++;

	if(pthread_detach(tracer)) goto out;

	return;

	out_tdata:
	loge(LOG_FATAL, __FILE__, __LINE__);
	free(tdata->hopstr);
	free(tdata->tm);
	free(tdata);
	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
} /* }}} */

static void prober_probe_reply(struct confirm_query *q) /* {{{ */
{
	logd(LOG_EXTRA, "query dst ");
	logip(LOG_EXTRA, q->dst);
	logd(LOG_EXTRA, " ttl %d flowid %d -> ", q->ttl, q->flowid);
	logip(LOG_EXTRA, q->ip);
	logd(LOG_EXTRA, "\n");

	struct prober *p = (struct prober *)q->data;
	p->probe_cb(q->dst, q->ttl, q->flowid, q->ip, p->cb_data);
	confirm_query_destroy(q);
	p->refcnt--;
	return;
} /* }}} */

static void * prober_trace_thread(void *vdata) /* {{{ */
{
	struct trace_data *data = (struct trace_data *)vdata;
	char *buf = NULL;

	assert(data->ttl == -1);

	char addr[INET_ADDRSTRLEN];
	logd(LOG_INFO, "%s starting\n", __func__);
	if(!inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN)) goto out;

	char date[256];
	strftime(date, 256, "%Y%m%d%H%M%S", data->tm);

	char *format = "%s -a exhaustive -n -p icmp %s > "
			"run.paristr.%s.%s.out";
	char cmd[1024];
	sprintf(cmd, format, data->prober->paristr_path, addr, date, addr);

	char fn[256];
	sprintf(fn, "run.paristr.%s.%s.out", date, addr);

	for(int i = 0; i < PROBER_MAX_PARISTR_TRIES; i++) {
		if(-1 == system(cmd)) continue;
		logd(LOG_INFO, "%s paristr completed, try %d\n", __func__, i);
		buf = prober_read_file(fn);
		if(buf) break;
	}

	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	if(!buf) {
		logd(LOG_DEBUG, "%s: no paristr output.\n", __func__);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}

	data->prober->trace_cb(buf, data->dst, data->ttl,
			data->prober->cb_data);

	logd(LOG_INFO, "%s finishing\n", __func__);
	data->prober->refcnt--;
	assert(data->hopstr == NULL);
	free(data->tm);
	free(data);
	pthread_exit((void *)0);
} /* }}} */

static void * prober_remap_thread(void *vdata) /* {{{ */
{
	struct trace_data *data = (struct trace_data *)vdata;
	char aux[PATH_STR_BUF];
	char *buf = NULL;

	if(data->hopstr == NULL) {
		logd(LOG_INFO, "%s bug; remaprt requires hopstr\n", __func__);
		goto out;
	}

	logd(LOG_INFO, "%s starting remaprt\n", __func__);

	char date[256];
	strftime(date, 256, "%Y%m%d%H%M%S", data->tm);

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN)) goto out;

	logd(LOG_INFO, "%s time: %s parameters: interface %s ttl %d "
			"destination %s hopstr %s\n", __func__,
			date, data->prober->iface, data->ttl, addr,
			data->hopstr);

	char *format = "%s -i %s -p '%s' -d %s -t %d -l remaprt.log > "
			"run.remaprt.%s.%s.out";
	char cmd[1024];
	sprintf(cmd, format, data->prober->remaprt_path, data->prober->iface,
			data->hopstr, addr, data->ttl, date, addr);

	char fn[256];
	sprintf(fn, "run.remaprt.%s.%s.out", date, addr);

	for(int i = 0; i < PROBER_MAX_PARISTR_TRIES; i++) {
		if(-1 == system(aux)) continue;
		logd(LOG_INFO, "%s remaprt completed, try %d\n", __func__, i);
		buf = prober_read_file(fn);
		if(buf) break;
	}

	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	if(!buf) {
		logd(LOG_DEBUG, "%s: no remaprt output.\n", __func__);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}

	data->prober->trace_cb(buf, data->dst, data->ttl,
			data->prober->cb_data);

	logd(LOG_INFO, "%s finishing\n", __func__);
	data->prober->refcnt--;
	free(data->tm);
	free(data->hopstr);
	free(vdata);
	pthread_exit((void *)0);
} /* }}} */

static char * prober_read_file(const char *fn)/*{{{*/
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

	close(fd);
	unlink(fn);
	return buf;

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
