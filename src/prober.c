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
};

struct trace_data {
	uint32_t dst;
	struct prober *prober;
	char *paristr_path;
};

static void prober_probe_reply(struct confirm_query *q);
static void * prober_trace_thread(void *vdata);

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
	char *buf;
	struct trace_data *data = (struct trace_data *)vdata;
	char *format = "%s -a exhaustive -n -p icmp %s > run.%s.out";
	char aux[128];

	logd(LOG_INFO, "%s starting\n", __func__);

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN)) goto out;
	sprintf(aux, format, data->paristr_path, addr, addr);
	if(-1 == system(aux)) goto out;

	logd(LOG_INFO, "%s paristr completed\n", __func__);

	sprintf(aux, "run.%s.out", addr);
	int fd = open(aux, O_RDONLY);
	if(fd == -1) goto out_rmfile;

	off_t size = lseek(fd, 0, SEEK_END);
	if(size == -1) goto out_fdclose;
	if(size == 0) goto out_fdclose; /* paristr crash */
	if(-1 == lseek(fd, 0, SEEK_SET)) goto out_fdclose;

	buf = malloc(size+1);
	if(!buf) logea(__FILE__, __LINE__, NULL);
	buf[size] = '\0';
	if(size == read(fd, buf, size)) {
		data->prober->trace_cb(buf, data->prober->cb_data);
	} else {
		loge(LOG_FATAL, __FILE__, __LINE__);
		free(buf);
	}

	logd(LOG_INFO, "%s finishing\n", __func__);
	close(fd);
	sprintf(aux, "run.%s.out", addr);
	unlink(aux);
	data->prober->refcnt--;
	free(vdata);
	pthread_exit((void *)0);

	out_fdclose:
	loge(LOG_FATAL, __FILE__, __LINE__);
	close(fd);
	out_rmfile:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	sprintf(aux, "run.%s.out", addr);
	unlink(aux);
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	buf = malloc(256);
	if(!buf) logea(__FILE__, __LINE__, NULL);
	char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
	sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	data->prober->trace_cb(buf, data->prober->cb_data);
	data->prober->refcnt--;
	free(vdata);
	pthread_exit((void *)0);
} /* }}} */
