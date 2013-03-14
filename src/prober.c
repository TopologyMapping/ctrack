#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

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
struct prober {
	prober_probe_cb probe_cb;
	prober_trace_cb trace_cb;
	void *cb_data;
	struct confirm *confirm;
	char *paristr_path;
	int refcnt;

	/* CHANGED */
	char *remaprt_path;
	char *iface;
};

struct trace_data {
	uint32_t dst;
	struct prober *prober;
	char *paristr_path;

	/* CHANGED */
	char *remaprt_path;
	char *iface;
	char *hopstr;
	int ttl;
};

static void prober_probe_reply(struct confirm_query *q);
static void * prober_trace_thread(void *vdata);
static void * prober_remap_thread(void *vdata);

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

void prober_trace(struct prober *p, uint32_t dst) { /* {{{ */
	struct trace_data *vdata = malloc(sizeof(struct trace_data));
	if(!vdata) logea(__FILE__, __LINE__, NULL);
	vdata->dst = dst;
	vdata->ttl = -1;
	vdata->prober = p;
	vdata->paristr_path = p->paristr_path;
	pthread_t tracer;
	if(pthread_create(&tracer, NULL, prober_trace_thread, vdata)) {
		goto free_vdata;
	}
	p->refcnt++;

	if(pthread_detach(tracer)) goto out;

	return;

	free_vdata:
	loge(LOG_FATAL, __FILE__, __LINE__);
	free(vdata);
	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
} /* }}} */

void prober_remap(struct prober *p, uint32_t dst, int ttl, 
		char *hopstr) { /* {{{ */
	struct trace_data *vdata = malloc(sizeof(struct trace_data));
	if(!vdata) logea(__FILE__, __LINE__, NULL);
	vdata->dst = dst;
	vdata->prober = p;
	vdata->paristr_path = p->paristr_path;

	/* Remaprt data */
	vdata->remaprt_path = p->remaprt_path;
	vdata->iface = p->iface;
	vdata->hopstr = hopstr;
	vdata->ttl = ttl;

	pthread_t tracer;

	if(pthread_create(&tracer, NULL, prober_remap_thread, vdata)) {
		goto free_vdata;
	}
	p->refcnt++;

	if(pthread_detach(tracer)) goto out;

	return;

	free_vdata:
	loge(LOG_FATAL, __FILE__, __LINE__);
	free(vdata);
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
	char *format = "%s -a exhaustive -n -p icmp %s > run.paristr.%04d%02d%02d%02d%02d%02d.%s.out";
	char aux[128];
	char addr[INET_ADDRSTRLEN];
	char *buf = NULL;

	/* Timestamp stuff */
	time_t rawtime;
	struct tm tm;
	time(&rawtime);
	if(!gmtime_r(&rawtime, &tm)) return 0;


	logd(LOG_INFO, "%s starting\n", __func__);
	if(!inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN)) goto out;

	for(int i = 0; i < PROBER_MAX_PARISTR_TRIES; i++) {
		sprintf(aux, format, data->paristr_path, addr, tm.tm_year + 1900, 
			tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, addr);
		if(-1 == system(aux)) continue;

		logd(LOG_INFO, "%s paristr completed, try %d\n", __func__, i);

		sprintf(aux, "run.paristr.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);
		int fd = open(aux, O_RDONLY);
		if(fd == -1) goto for_rmfile;

		off_t size = lseek(fd, 0, SEEK_END);
		if(size == -1) goto for_fdclose;
		if(size == 0) {
			logd(LOG_INFO, "%s size==0, paristr crash\n", __func__);
			goto for_fdclose;
		}
		if(-1 == lseek(fd, 0, SEEK_SET)) goto for_fdclose;

		buf = malloc(size+1);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		buf[size] = '\0';
		if(size != read(fd, buf, size)) goto for_freebuf;

		close(fd);
		sprintf(aux, "run.paristr.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);
		//unlink(aux);
		break;

		for_freebuf:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		free(buf);
		buf = NULL;
		for_fdclose:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		close(fd);
		for_rmfile:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		sprintf(aux, "run.paristr.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);
		//unlink(aux);
	}

	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	if(!buf) {
		logd(LOG_DEBUG, "%s: couldn't get paristr output.\n", __func__);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}
	data->prober->trace_cb(buf, data->dst, data->ttl, data->prober->cb_data);

	logd(LOG_INFO, "%s finishing\n", __func__);
	data->prober->refcnt--;
	free(vdata);
	pthread_exit((void *)0);
} /* }}} */

static void * prober_remap_thread(void *vdata) /* {{{ */
{
	struct trace_data *data = (struct trace_data *)vdata;
	char *format = "%s -i %s -p '%s' -d %s -t %d > run.remaprt.%04d%02d%02d%02d%02d%02d.%s.out";
	char aux[5000]; // GIANT number!
	char addr[INET_ADDRSTRLEN];
	char *buf = NULL;

	/* Timestamp stuff */
	time_t rawtime;
	struct tm tm;
	time(&rawtime);
	if(!gmtime_r(&rawtime, &tm)) return 0;

	if (data->hopstr == NULL) {
		logd(LOG_INFO, "%s BUG! Remaprt can't start without hopstr\n", __func__);
		return NULL;
	}

	logd(LOG_INFO, "%s starting remaprt\n", __func__);

	/* For TESTING purposes */
	logd(LOG_INFO, "%s parameters: interface %s ttl %d hopstr %s\n", __func__, data->iface, 
		data->ttl, data->hopstr);

	if(!inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN)) goto out;

	for(int i = 0; i < PROBER_MAX_PARISTR_TRIES; i++) {
		sprintf(aux, format, data->remaprt_path, data->iface, data->hopstr, addr, data->ttl, 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, addr);
		if(-1 == system(aux)) continue;

		logd(LOG_INFO, "%s remaprt completed, try %d\n", __func__, i);

		sprintf(aux, "run.remaprt.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);

		int fd = open(aux, O_RDONLY);
		if(fd == -1) goto for_rmfile;

		off_t size = lseek(fd, 0, SEEK_END);
		if(size == -1) goto for_fdclose;
		if(size == 0) {
			logd(LOG_INFO, "%s size==0, remaprt crash\n", __func__);
			goto for_fdclose;
		}
		if(-1 == lseek(fd, 0, SEEK_SET)) goto for_fdclose;

		buf = malloc(size+1);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		buf[size] = '\0';
		if(size != read(fd, buf, size)) goto for_freebuf;

		close(fd);
		sprintf(aux, "run.remaprt.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);

		//unlink(aux);
		break;

		for_freebuf:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		free(buf);
		buf = NULL;
		for_fdclose:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		close(fd);
		for_rmfile:
		loge(LOG_DEBUG, __FILE__, __LINE__);
		sprintf(aux, "run.remaprt.%04d%02d%02d%02d%02d%02d.%s.out", 
			tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, 
			tm.tm_min, tm.tm_sec, addr);

		//unlink(aux);
	}

	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	if(!buf) {
		logd(LOG_DEBUG, "%s: couldn't get remaprt output.\n", __func__);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}
	data->prober->trace_cb(buf, data->dst, data->ttl, data->prober->cb_data);

	logd(LOG_INFO, "%s finishing\n", __func__);
	data->prober->refcnt--;
	free(vdata);
	pthread_exit((void *)0);
} /* }}} */
