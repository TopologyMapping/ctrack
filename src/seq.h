#ifndef __SEQ_H__
#define __SEQ_H__

#include <inttypes.h>

struct seq;

/* creates a sequencer with uniform probing rates. you may set dsts to NULL
 * to initialize an empty, unusable sequencer. */
struct seq * seq_create(const uint32_t *dsts, int ndsts);
void seq_destroy(struct seq *s);

/* updates the probing rates for destinations. [rates] should be given as
 * fractions * of the total probing rate so that sum(rates) = 1. [seq_updates]
 * makes copies of both [dsts] and [rates]. */
void seq_update(struct seq *s, const uint32_t *dsts, const double *rates,
		int ndsts);

/* gets the next dst in line for probing. */
uint32_t seq_pop(struct seq *s);

int seq_gen(struct seq *s);

#endif
