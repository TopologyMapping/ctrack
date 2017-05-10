#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <assert.h>

#include <sys/wait.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <pthread.h>

#include "log.h"
#include "prober.h"
#include "dtrack.h"
#include "path.h"
#include "timespec.h"
#include "virttime.h"

#define PATH_SKIP_FIELDS 5

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct prober_emu {
	struct dtrack *dt;
	struct pathdb *pathdb;
	FILE* paths_fd;
	FILE* changes_fd;
	struct timespec now;
	struct path *next_path;
};

static struct prober_emu *static_pe;

static int n2m[] = {6, 6, 11, 16, 21,
			27, 33, 38, 44, 51,
			57, 63, 70, 76, 83,
			90, 96};

static void prober_destroy(struct prober *p);
static void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl,
		uint8_t flowid);
static void prober_remap(struct prober *p, const struct probereq *req);

static int prober_emu_gettime(clockid_t clk, struct timespec *ts);
static int prober_emu_nanosleep(const struct timespec *req,
		struct timespec *rem);

static struct probereq * prober_request_create(int request, uint32_t dst,
		uint8_t ttl, const char *timestr, const char *hopstr);
static void prober_request_destroy(struct probereq *req);
static void prober_request_destroy_map(void *key, void *value, void *dummy);
static int prober_request_cmp_dst(const void *r1, const void *r2, void *dummy);

static char * prober_read_file(const char *fn, int *nprobes);
static int cmp_uint32_ptr(const void *v1, const void *v2);
static struct path * prober_emu_next_path(struct prober_emu *pe);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct prober * prober_emulator_create(const struct opts *opts, /* {{{ */
		prober_probe_cb p, prober_trace_cb t, void *cb_data) {
	struct prober *prober = malloc(sizeof(*prober));
	if(!prober) logea(__FILE__, __LINE__, NULL);

	prober->destroy = prober_destroy;
	prober->probe = prober_probe;
	prober->remap = prober_remap;
	prober->request_create = prober_request_create;
	prober->request_destroy = prober_request_destroy;
	prober->request_destroy_map = prober_request_destroy_map;
	prober->request_cmp_dst = prober_request_cmp_dst;

	prober->gettime = prober_emu_gettime;
	prober->nanosleep = prober_emu_nanosleep;

	prober->probe_cb = p;
	prober->trace_cb = t;
	prober->cb_data = cb_data;

	struct prober_emu *pe = malloc(sizeof(*pe));
	if(!pe) logea(__FILE__, __LINE__, NULL);
	assert(static_pe == NULL);
	static_pe = pe;
	prober->prober_data = pe;

	pe->dt = (struct dtrack *)cb_data;
	pe->pathdb = pathdb_create(1);

	logd(LOG_INFO, "%s:%d opening %s\n", __FILE__, __LINE__,
			opts->emulator_paths_fn);
	pe->paths_fd = fopen(opts->emulator_paths_fn, "r");
	if(!pe->paths_fd) logea(__FILE__, __LINE__, NULL);

	char outfn[PATH_STR_BUF];
	sprintf(outfn, "%s/emu-changes.txt", opts->output_dir);
	logd(LOG_INFO, "%s:%d opening %s\n", __FILE__, __LINE__, outfn);
	pe->changes_fd = fopen(outfn, "w");
	if(!pe->changes_fd) logea(__FILE__, __LINE__, NULL);

	timespec_fromdouble(0.0, &(pe->now));

	uint32_t *dstlist = calloc(pe->dt->dstcnt, sizeof(uint32_t));
	if(!dstlist) logea(__FILE__, __LINE__, NULL);
	for(int i = 0; i < pe->dt->dstcnt; i++) {
		struct path *path = prober_emu_next_path(pe);
		if(!path) goto out_read;
		dstlist[i] = path_dst(path);
		pe->now = path_tstamp(path);
		pathdb_alias(pe->pathdb, path);
		path_destroy(path);
	}

	qsort(dstlist, pe->dt->dstcnt, sizeof(uint32_t), cmp_uint32_ptr);
	for(int i = 1; i < pe->dt->dstcnt; i++) {
		if(dstlist[i] == dstlist[i-1]) goto out_missing_dst;
	}
	free(dstlist);

	pe->next_path = prober_emu_next_path(pe);
	vt_set_dtrack(pe->dt);
	pe->dt->tstamp = pe->now;
	return prober;

	out_missing_dst:
	free(dstlist);
	logd(LOG_FATAL, "paths file %s does not start with "
			"%d (dstcnt) distinct lines\n",
			opts->emulator_paths_fn, pe->dt->dstcnt);
	prober_destroy(prober);
	logea(__FILE__, __LINE__, NULL);
	out_read:
	free(dstlist);
	logd(LOG_FATAL, "paths file %s has less than %d (dstcnt) lines\n",
			opts->emulator_paths_fn, pe->dt->dstcnt);
	prober_destroy(prober);
	logea(__FILE__, __LINE__, NULL);
} /* }}} */

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void prober_destroy(struct prober *p) { /* {{{ */
	struct prober_emu *pe = p->prober_data;
	fclose(pe->paths_fd);
	pathdb_destroy(pe->pathdb);
	path_destroy(pe->next_path);
	fclose(pe->paths_fd);
	fclose(pe->changes_fd);
	free(pe);
	free(p);
} /* }}} */

static void prober_probe(struct prober *p, uint32_t dst, uint8_t ttl, /* {{{ */
		uint8_t flowid)
{
	struct prober_emu *pe = p->prober_data;
	struct path *path = pathdb_get_current(pe->pathdb, dst);
	uint32_t answer = path_ip(path, ttl, flowid);

	char dstaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	char ipaddr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &dst, dstaddr, INET_ADDRSTRLEN);
	inet_ntop(AF_INET, &answer, ipaddr, INET_ADDRSTRLEN);
	logd(LOG_EXTRA, "query dst %s ttl %d flowid %d -> %s\n", dstaddr,
			(int)ttl, (int)flowid, ipaddr);

	p->probe_cb(dst, ttl, flowid, answer, p->cb_data);
} /* }}} */

static void prober_remap(struct prober *p, const struct probereq *req) /*{{{*/
{
	struct prober_emu *pe = p->prober_data;
	const struct path *path = pathdb_get_current(pe->pathdb, req->dst);
	int nprobes = 0;
	for(int i = 0; i < path_length(path); i++) {
		struct pathhop *hop = path_hop(path, i);
		nprobes += n2m[pathhop_nifaces(hop)];
	}
	char *pathstr = path_tostr(path);
	p->trace_cb(pathstr, req->dst, PROBER_REMAP_PARISTR, nprobes,
			p->cb_data);
} /* }}} */

static int cmp_uint32_ptr(const void *v1, const void *v2)/*{{{*/
{
	uint32_t *i1 = (uint32_t *)v1;
	uint32_t *i2 = (uint32_t *)v2;
	return (*i1 > *i2) - (*i1 < *i2);
}/*}}}*/

static struct path * prober_emu_next_path(struct prober_emu *pe)/*{{{*/
{
	char line[PATH_STR_BUF];
	if(!fgets(line, PATH_STR_BUF, pe->paths_fd))
		return NULL;

	char *start = line;
	for(int j = 0; j < PATH_SKIP_FIELDS; j++)
		start = strchr(start, ' ') + 1;
	assert(*(start-2) == 'r'); // paristr should be field 4

	return path_create_str(start);
}/*}}}*/

static int prober_emu_gettime(clockid_t clk, struct timespec *ts)/*{{{*/
{
	*ts = static_pe->now;
	return 0;
}/*}}}*/

static int prober_emu_nanosleep(const struct timespec *req,/*{{{*/
		struct timespec *rem)
{
	struct prober_emu *pe = static_pe;
	timespec_add(pe->now, *req, &(pe->now));
	assert(pe->next_path != NULL);
	while(timespec_cmp(pe->now, path_tstamp(pe->next_path)) > 0) {
		uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
				PATH_DIFF_FLAG_FILL_MISSING |
				PATH_DIFF_FLAG_IGNORE_BALANCERS;
		struct path *old = pathdb_get_current(pe->pathdb,
				path_dst(pe->next_path));
		assert(old);
		int changes = path_diff(old, pe->next_path, flags);
		if(changes) {
			char *str = path_tostr(pe->next_path);
			fprintf(pe->changes_fd, "%s\n", str);
			free(str);
		}
		pathdb_alias(pe->pathdb, pe->next_path);

		path_destroy(pe->next_path);
		pe->next_path = prober_emu_next_path(pe);
		if(pe->next_path == NULL) {
			pe->dt->flags |= DTRACK_FLAG_STOP;
			break;
		}
	}
	return 0;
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

