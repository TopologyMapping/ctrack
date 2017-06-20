#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>

#include "map.h"
#include "log.h"

/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct seq {
	int gen;
	int cgen;
	int ndsts;
	uint32_t *dsts;
	double *bucket;
	double *inc;
	struct pavl_table *sched;
	struct pavl_table *nsched;
	struct pavl_table *csched;
	int *lastupd;
};

struct probe {
	int gen;
	int i;
};
static int probe_cmp(const void *v1, const void *v2, void *dummy);
static void probe_free(void *vprobe, void *dummy);

static void seq_update_csched(struct seq *s);

static void dst2idx_free_func(void *key, void *value, void *dummy);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
void seq_update(struct seq *s, const uint32_t *dsts, /* {{{ */
		const double *inc, int ndsts)
{
	int i;

	logd(LOG_EXTRA, "%s: ndsts=%d\n", __func__, ndsts);

	struct pavl_map *dst2idx = map_create(map_cmp_uint32, NULL, NULL);
	if(!dst2idx) logea(__FILE__, __LINE__, "map_create failed");
	for(i = 0; i < s->ndsts; i++) {
		int *idx = malloc(sizeof(int));
		if(!idx) logea(__FILE__, __LINE__, NULL);
		*idx = i;
		map_insert(dst2idx, &(s->dsts[i]), idx);
	}

	double normfactor = 0;
	double *bucket = malloc(ndsts * sizeof(double));
	if(!bucket) logea(__FILE__, __LINE__, NULL);
	if(s->gen == 0) {
		for(i = 0; i < ndsts; i++) {
			bucket[i] = (double)i*2.0/ndsts/(ndsts-1);
			normfactor += bucket[i];
		}
		assert(fabs(normfactor - 1) < 1e-12);
	} else {
		for(i = 0; i < ndsts; i++) {
			double cnt = 0;
			int *idx = map_find(dst2idx, &dsts[i], NULL);
			if(idx) {
				double upd = s->inc[*idx] * (
						s->gen - s->lastupd[*idx]);
				cnt = s->bucket[*idx] + upd;
			}
			bucket[i] = cnt;
			normfactor += cnt;
		}
	}

	map_destroy(dst2idx, dst2idx_free_func);

	struct pavl_table *sched = pavl_create(probe_cmp, NULL, NULL);
	if(!sched) logea(__FILE__, __LINE__, "pavl_create failed");
	struct pavl_table *nsched = pavl_create(probe_cmp, NULL, NULL);
	if(!nsched) logea(__FILE__, __LINE__, "pavl_create failed");

	for(i = 0; i < ndsts; i++) {
		bucket[i] += (1 - normfactor)/ndsts;
		struct probe *p = malloc(sizeof(struct probe));
		if(!p) logea(__FILE__, __LINE__, NULL);
		p->i = i;
		if(bucket[i] < 0) {
			p->gen = s->gen + (int)(-bucket[i]/inc[i]) + 1;
			pavl_assert_insert(nsched, p);
		}
		else {
			p->gen = s->gen + (int)((1 - bucket[i])/inc[i]) - 1;
			pavl_assert_insert(sched, p);
		}
	}
	
	uint32_t *newdsts = malloc(ndsts*sizeof(uint32_t));
	if(!newdsts) logea(__FILE__, __LINE__, NULL);
	memcpy(newdsts, dsts, ndsts*sizeof(uint32_t));
	double *newinc = malloc(ndsts*sizeof(double));
	if(!newinc) logea(__FILE__, __LINE__, NULL);
	memcpy(newinc, inc, ndsts*sizeof(double));

	if(s->gen >= 0) {
		free(s->bucket);
		free(s->dsts);
		free(s->inc);
		free(s->lastupd);
		pavl_destroy(s->sched, probe_free);
		pavl_destroy(s->nsched, probe_free);
		pavl_destroy(s->csched, probe_free);
	}
	s->gen = (s->gen > 0) ? s->gen : 0;
	s->cgen = (s->cgen > 0) ? s->cgen : 0;
	s->ndsts = ndsts;
	s->bucket = bucket;
	s->dsts = newdsts;
	s->inc = newinc;
	s->sched = sched;
	s->nsched = nsched;
	s->csched = pavl_create(probe_cmp, NULL, NULL);
	s->lastupd = malloc(ndsts * sizeof(unsigned));
	for(i = 0; i < ndsts; i++) s->lastupd[i] = s->gen;
} /* }}} */

struct seq * seq_create(const uint32_t *dsts, int ndsts) /* {{{ */
{
	struct seq *seq = malloc(sizeof(struct seq));
	if(!seq) logea(__FILE__, __LINE__, NULL);

	seq->gen = -1;
	seq->cgen = -1;
	seq->ndsts = 0;
	seq->dsts = NULL;
	seq->bucket = NULL;
	seq->inc = NULL;
	seq->sched = NULL;
	seq->nsched = NULL;
	seq->csched = NULL;
	seq->lastupd = NULL;

	if(ndsts > 0 && dsts != NULL) {
		double *incs = malloc(ndsts*sizeof(double));
		if(!incs) logea(__FILE__, __LINE__, NULL);
		for(int i = 0; i < ndsts; i++) {
			incs[i] = 1.0/ndsts;
		}
		seq_update(seq, dsts, incs, ndsts);
		free(incs);
	}

	return seq;
} /* }}} */

void seq_destroy(struct seq *s) /* {{{ */
{
	if(s->gen >= 0) {
		free(s->bucket);
		free(s->dsts);
		free(s->inc);
		free(s->lastupd);
		pavl_destroy(s->sched, probe_free);
		pavl_destroy(s->nsched, probe_free);
		pavl_destroy(s->csched, probe_free);
	}
	free(s);
} /* }}} */

uint32_t seq_pop(struct seq *s) /* {{{ */
{
	logd(LOG_EXTRA, "%s: gen=%d\n", __func__, s->gen);

	seq_update_csched(s);

	struct pavl_traverser trav;
	struct probe *p;

	p = pavl_t_first(&trav, s->csched);
	pavl_assert_delete(s->csched, p);

	s->bucket[p->i] += s->inc[p->i] * (s->gen - s->lastupd[p->i]);
	s->lastupd[p->i] = s->gen;
	s->bucket[p->i] -= 1;

	if(s->bucket[p->i] < 0) {
		p->gen = s->gen + (int)(-s->bucket[p->i]/s->inc[p->i]) + 1;
		pavl_assert_insert(s->nsched, p);
	}
	else {
		p->gen = s->gen + (int)((1 - s->bucket[p->i])/s->inc[p->i]) - 1;
		pavl_assert_insert(s->sched, p);
	}

	s->gen += 1;

	assert(pavl_count(s->sched) + pavl_count(s->nsched) +
			pavl_count(s->csched) == s->ndsts);

	return s->dsts[p->i];
} /* }}} */

int seq_gen(struct seq *s) { return s->gen; }

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void seq_update_csched(struct seq *s) /* {{{ */
{
	int reset = 0;
	struct pavl_traverser trav;
	struct probe *p, *next_p;

	logd(LOG_EXTRA, "%s: entering\n", __func__);

	p = pavl_t_first(&trav, s->nsched);
	while(p && p->gen == s->gen) {
		next_p = pavl_t_next(&trav);
		pavl_assert_delete(s->nsched, p);
		int timeto = (int)((1 - s->bucket[p->i])/s->inc[p->i]) - 1;
		p->gen = s->lastupd[p->i] + timeto;
		pavl_assert_insert(s->sched, p);	
		if(p->gen <= s->cgen) reset = 1;
		p = next_p;
	}

	if(reset) {
		for(p = pavl_t_first(&trav, s->csched); p != NULL;
				p = pavl_t_next(&trav)) {
			pavl_assert_insert(s->sched, p);
		}
		pavl_destroy(s->csched, NULL);
		s->csched = pavl_create(probe_cmp, NULL, NULL);
	}

	assert(pavl_count(s->sched) + pavl_count(s->nsched) +
			pavl_count(s->csched) == s->ndsts);

	if(pavl_count(s->csched) > 0) return;

	p = pavl_t_first(&trav, s->sched);
	s->cgen = p->gen;
	while(p && p->gen == s->cgen) {
		pavl_assert_insert(s->csched, p);
		struct probe *next_p = pavl_t_next(&trav);
		pavl_assert_delete(s->sched, p);
		p = next_p;
	}

	assert(pavl_count(s->sched) + pavl_count(s->nsched) +
			pavl_count(s->csched) == s->ndsts);
} /* }}} */

static int probe_cmp(const void *v1, const void *v2, void *dummy) /* {{{ */
{
	struct probe *e1 = (struct probe *)v1;
	struct probe *e2 = (struct probe *)v2;
	return 2*((e1->gen > e2->gen) - (e1->gen < e2->gen)) +
			(e1->i > e2->i) - (e1->i < e2->i);
} /* }}} */

static void probe_free(void *vprobe, void *dummy) /* {{{ */
{
	assert(vprobe);
	free(vprobe);
} /* }}} */

static void dst2idx_free_func(void *key, void *value, void *dummy) /* {{{ */
{
	assert(value);
	free(value);
} /* }}} */
