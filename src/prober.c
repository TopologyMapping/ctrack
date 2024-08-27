#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <assert.h>
#include <sys/time.h>

#include <sys/wait.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <pthread.h>

#include "log.h"
#include "confirm.h"
#include "prober.h"

#define PROBER_MAX_REMAP_TRIES 3
#define PATH_STR_BUF 65535
#define SCAMPER_MAX_RATE 2000

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct prober {
	prober_probe_cb probe_cb;
	prober_trace_cb trace_cb;
	prober_event_cb event_cb;
	void *cb_data;
	struct confirm *confirm;
	char *scamper_path;
	char *remaprt_path;
	char *fastmda_path;
	uint16_t remaprt_icmpid;
	char *iface;
	int refcnt;
	int initial_ttl;
	int probing_rate;
	int scamper_port;
};

struct tracedata {
	struct prober *prober;
	int tool;
	char *cmdline;
	char *outfile;
	uint32_t dst;
	uint8_t ttl;
};

static void prober_probe_reply(struct confirm_query *q);
static void * prober_trace_thread(void *vdata);
static void * prober_remap_thread(void *vdata);
static char * prober_read_file(const char *fn, int *nprobes);

static struct tracedata * prober_tracedata_create(struct prober *prober,
		int tool, const struct probereq *req);
static void prober_tracedata_destroy(struct tracedata *data);
static char * prober_ident_str(void);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct prober * prober_create(const struct opts *opts, /* {{{ */
		prober_probe_cb p, prober_trace_cb t, prober_event_cb e, 
		void *cb_data) {
	struct prober *prober = malloc(sizeof(struct prober));
	if(!prober) logea(__FILE__, __LINE__, NULL);
	prober->probe_cb = p;
	prober->trace_cb = t;
	prober->event_cb = e;
	prober->cb_data = cb_data;
	prober->initial_ttl = opts->initial_ttl;
	prober->scamper_port = opts->scamper_port;
	prober->probing_rate = opts->budget_control ? opts->probing_budget : SCAMPER_MAX_RATE;
	prober->confirm = confirm_create(opts->iface, opts->icmpid, PROBER_REMAP_SCAMPER);
	
	prober->scamper_path = NULL;
	if(opts->scamper_path != NULL) prober->scamper_path = strdup(opts->scamper_path);
	
	prober->remaprt_path = NULL;
	if(opts->remaprt_path != NULL) prober->remaprt_path = strdup(opts->remaprt_path);

	prober->fastmda_path = NULL;
	if(opts->fastmda_path != NULL)	prober->fastmda_path = strdup(opts->fastmda_path);
	
	prober->iface = strdup(opts->iface);
	prober->remaprt_icmpid = opts->icmpid+1;


	logd(LOG_INFO, "%s icmpid used %d\n", __func__, opts->icmpid);
	if(!prober->scamper_path && !prober->fastmda_path) logea(__FILE__, __LINE__, NULL);
	prober->refcnt = 0;
	return prober;
} /* }}} */

void prober_destroy(struct prober *p) { /* {{{ */
	if(p->refcnt != 0) {
		logd(LOG_DEBUG, "%s: refcnt != 0\n", __func__);
		return;
	}
	confirm_destroy(p->confirm);
	if(p->scamper_path) free(p->scamper_path);
	if(p->remaprt_path) free(p->remaprt_path);
	free(p->iface);
	free(p);
	logd(LOG_INFO, "%s ok\n", __func__);
} /* }}} */

void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl, /* {{{ */
		uint8_t flowid, char *triggertime, uint64_t routing_event_id)
{
	struct confirm_query *q = confirm_query_create(dst, ttl, flowid);
	q->cb = prober_probe_reply;
	q->routing_event_id = routing_event_id;
	q->data = p;
	q->triggertime = strdup(triggertime);
	p->refcnt++;
	confirm_query(p->confirm, q);
} /* }}} */

void prober_remap(struct prober *p, const struct probereq *req) /* {{{ */
{
	struct tracedata *data;
	pthread_t tracer;
	if(PROBER_REMAP_REMAPRT & req->request) {
		logd(LOG_INFO, "%s remaprt\n", __func__);
		data = prober_tracedata_create(p, PROBER_REMAP_REMAPRT, req);
		if(pthread_create(&tracer, NULL, prober_remap_thread, data)) {
			logea(__FILE__, __LINE__, NULL);
		}
		logd(LOG_INFO, "%s: %s\n", __func__, data->cmdline);
		p->refcnt++;
		if(pthread_detach(tracer)) logea(__FILE__, __LINE__, NULL);
	}
	if(PROBER_REMAP_SCAMPER & req->request) {
		logd(LOG_INFO, "%s scamper\n", __func__);
		data = prober_tracedata_create(p, PROBER_REMAP_SCAMPER, req);
		if(pthread_create(&tracer, NULL, prober_remap_thread, data)) {
			logea(__FILE__, __LINE__, NULL);
		}
		p->refcnt++;
		if(pthread_detach(tracer)) logea(__FILE__, __LINE__, NULL);
	}
	if(PROBER_REMAP_FAST_MDA & req->request) {
		logd(LOG_INFO, "%s fastmda\n", __func__);
		data = prober_tracedata_create(p, PROBER_REMAP_FAST_MDA, req);
		if(pthread_create(&tracer, NULL, prober_remap_thread, data)) {
			logea(__FILE__, __LINE__, NULL);
		}
		p->refcnt++;
		if(pthread_detach(tracer)) logea(__FILE__, __LINE__, NULL);
	}
} /* }}} */

static void prober_probe_reply(struct confirm_query *q) /* {{{ */
{
	char dstaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char ipaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(q->dst), dstaddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &(q->ip), ipaddr, INET_ADDRSTRLEN);

	logd(LOG_EXTRA, "%s query dst %s ttl %d flowid %d -> %s\n", __func__, dstaddr,
			q->ttl, q->flowid, ipaddr);

	struct prober *p = (struct prober *)q->data;
	if(q->routing_event_id == 0){
		p->probe_cb(q->dst, q->ttl, q->flowid, q->ip, p->cb_data, 
			q->triggertime, q->routing_event_id);
	} else {
		p->event_cb(q->dst, q->ttl, q->flowid, q->ip, p->cb_data, 
			q->triggertime, q->routing_event_id);
	}

	confirm_query_destroy(q);
	p->refcnt--;
	return;
} /* }}} */

static void process_scamper_output(char *outfile){
	char cmd_warts2dtrack[300], warts_file[300];
	snprintf(warts_file, 300, "%s.warts", outfile);
	char *fmt = "cat %s | sc_warts2json | sc_json2dtrack > %s";
	snprintf(cmd_warts2dtrack, 300, fmt, warts_file, outfile);
	int status = system(cmd_warts2dtrack);
	unlink(warts_file);
	if((status == -1) || (!WIFEXITED(status)) ||
		(WEXITSTATUS(status) != EXIT_SUCCESS)) {
		logd(LOG_INFO, "fail to convert to dtrack format: %s\n", cmd_warts2dtrack);
	}
}

static void process_fastmda_output(char *outfile){
	char cmd_json2dtrack[300], json_file[300];
	snprintf(json_file, 300, "%s.json", outfile);
	char *fmt = "cat %s | sc_json2dtrack > %s";
	snprintf(cmd_json2dtrack, 300, fmt, json_file, outfile);
	int status = system(cmd_json2dtrack);
	unlink(json_file);
	if((status == -1) || (!WIFEXITED(status)) ||
		(WEXITSTATUS(status) != EXIT_SUCCESS)) {
		logd(LOG_INFO, "fail to convert to dtrack format: %s\n", cmd_json2dtrack);
	}
}

static void * prober_remap_thread(void *vdata) /* {{{ */
{
	struct tracedata *data = (struct tracedata *)vdata;
	char *buf = NULL;
	int nprobes = 0;
	char addr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(data->dst), addr, INET_ADDRSTRLEN);

	logd(LOG_INFO, "cmdline: %s\n", data->cmdline);

	char *start_remap = prober_ident_str();
	for(int i = 0; i < PROBER_MAX_REMAP_TRIES; i++) {

		// struct timeval t1, t2;
    	// double elapsedTime;
		
		// char *timestr1 = prober_ident_str();
		// gettimeofday(&t1, NULL);
		// int status = system(data->cmdline);
		// gettimeofday(&t2, NULL);
		// char *timestr2 = prober_ident_str();
		// logd(LOG_INFO, "%s: %d %d %d %s %s %s\n", __func__, status, 
		// 		i, data->tool, addr, timestr1, timestr2);
		// free(timestr1);
		// free(timestr2);

		// elapsedTime = (t2.tv_sec - t1.tv_sec);
		// if(elapsedTime > 300 && data->tool == PROBER_REMAP_REMAPRT) {
		// 	printf("Remaprt delay problem: %s\n", addr);
		// 	exit(0);
		// }

		int status = system(data->cmdline);
		if((status == -1) || (!WIFEXITED(status)) ||
		 		(WEXITSTATUS(status) != EXIT_SUCCESS)) {
			logd(LOG_INFO, "FAILED CMD %d: %s\n", i, data->cmdline);
		 	unlink(data->outfile);
			// if(strstr(data->cmdline, "remaproute"))
			// 	exit(0);
		 	continue;
		}
		// Process the SCAMPER
		if(data->tool == PROBER_REMAP_SCAMPER) 
			process_scamper_output(data->outfile);
		// Process the MDA
		if(data->tool == PROBER_REMAP_FAST_MDA) 
			process_fastmda_output(data->outfile);

		buf = prober_read_file(data->outfile, &nprobes);
		if(buf) break;
	}

	if(!buf) {
		loge(LOG_FATAL, __FILE__, __LINE__);
		logd(LOG_DEBUG, "%s: no output: %s\n", __func__, data->cmdline);
		buf = malloc(256);
		if(!buf) logea(__FILE__, __LINE__, NULL);
		char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
		sprintf(buf, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
	}

	data->prober->trace_cb(buf, data->dst, data->tool, nprobes,\
		data->prober->cb_data, start_remap);

	free(start_remap);
	data->prober->refcnt--;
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
	logd(LOG_DEBUG, "HERE %s:%s\n", __func__, buf);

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
	//if(strstr(fn, "mda"))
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
struct probereq * prober_request_create(int request, uint32_t dst, /*{{{*/
		uint8_t ttl, const char *timestr, const char *hopstr)
{
	struct probereq *req = malloc(sizeof(*req));
	if(!req) logea(__FILE__, __LINE__, NULL);
	req->request = request;
	req->pending = request | PROBER_FIRST_REMAP;
	if(!hopstr || strlen(hopstr) == 0) {
		req->request &= ~PROBER_REMAP_REMAPRT;
		req->pending &= ~PROBER_REMAP_REMAPRT;
	}
	req->dst = dst;
	assert(ttl < 64);
	req->ttl = ttl;
	req->timestr = strdup(timestr);
	if(!req->timestr) logea(__FILE__, __LINE__, NULL);
	req->timestr_fastmda = NULL;
	req->timestr_remaprt = NULL;
	req->timestr_scamper = NULL;
	req->hopstr = NULL;
	req->routing_event_id = 0;
	if(hopstr && strlen(hopstr) != 0) {
		assert(PROBER_REMAP_REMAPRT & request);
		req->hopstr = strdup(hopstr);
		if(!req->hopstr) logea(__FILE__, __LINE__, NULL);
	}
	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(req->dst), dst_str, INET_ADDRSTRLEN);
	logd(LOG_DEBUG, "%s: creating req_x %s %d %d\n", __func__, dst_str, req->request, req->pending);
	req->data = NULL;
	return req;
}/*}}}*/

void prober_request_destroy(struct probereq *req)/*{{{*/
{
	free(req->timestr);
	if(req->hopstr) free(req->hopstr);
	free(req);
}/*}}}*/

void prober_request_destroy_map(void *key, void *value, void *dummy)/*{{{*/
{
	prober_request_destroy((struct probereq *)value);
}/*}}}*/

int prober_request_cmp_dst(void *vr1, void *vr2, void *d)/*{{{*/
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
			logd(LOG_INFO, "%s remaprt\n", __func__);
			snprintf(data->outfile, CMDLINE_LEN, filefmt, "remaprt",
					req->timestr, addr);

			assert(req->hopstr != NULL);
			char *fmt = "sudo %s -i %s -o '%s' -d %s -t %d -x %d "
			 		"-l remaprt.log.txt.%s > %s";
			// char *fmt = "sudo %s -i %s -o '%s' -d %s -t %d -x %d > %s";
			data->cmdline = malloc(CMDLINE_LEN);
			if(!data->cmdline) logea(__FILE__, __LINE__, NULL);
			chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
					prober->remaprt_path, prober->iface,
					req->hopstr, addr, req->ttl,
					prober->remaprt_icmpid, addr, data->outfile);
			if(chars >= CMDLINE_LEN) logea(__FILE__, __LINE__, NULL);
			logd(LOG_INFO, "%s:%s\n",  __func__, data->cmdline);
			break;
		}
		case PROBER_REMAP_SCAMPER: {
			logd(LOG_INFO, "sudo %s scamper\n", __func__);
			snprintf(data->outfile, CMDLINE_LEN, filefmt, "scamper",
					req->timestr, addr);

			char *fmt;
			data->cmdline = malloc(CMDLINE_LEN);
			if(!data->cmdline) logea(__FILE__, __LINE__, NULL);

			if(prober->scamper_port != 0){
				fmt = "echo \"tracelb -P icmp-echo -f %d %s\" | sc_attach -i - -o - -p %d > %s.warts";
				chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
					prober->initial_ttl, addr, prober->scamper_port,
					data->outfile);

			} else {
				fmt = "sudo %s -p %d -O warts -c \"tracelb -P icmp-echo -f %d\" -i %s > %s.warts";
				chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
					prober->scamper_path, prober->probing_rate,
					prober->initial_ttl, addr, data->outfile);
			}

			if(chars >= CMDLINE_LEN) logea(__FILE__, __LINE__, NULL);
			break;
		}
		case PROBER_REMAP_FAST_MDA: {
			logd(LOG_INFO, "%s fastmda\n", __func__);
			snprintf(data->outfile, CMDLINE_LEN, filefmt, "fast-mda-traceroute",
					req->timestr, addr);
			char *fmt = "sudo %s --probing-rate %d --min-ttl %d --format scamper-json %s > %s.json 2> /dev/null";
			data->cmdline = malloc(CMDLINE_LEN);
			if(!data->cmdline) logea(__FILE__, __LINE__, NULL);
			chars = snprintf(data->cmdline, CMDLINE_LEN, fmt,
					prober->fastmda_path, prober->probing_rate, prober->initial_ttl, 
					addr, data->outfile);

			logd(LOG_INFO, "%s: %s\n", __func__, data->cmdline);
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

static char * prober_ident_str(void)/*{{{*/
{
	struct tm gmtm;
	time_t timett = time(NULL);
	gmtime_r(&timett, &gmtm);
	char *ident = malloc(256);
	if(!ident) logea(__FILE__, __LINE__, NULL);
	strftime(ident, 256, "%Y%m%d%H%M%S", &gmtm);
	return ident;
}/*}}}*/
