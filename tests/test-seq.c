#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "src/seq.h"
#include "src/log.h"

#define NTESTS 5
#define MAXDSTS 1000
#define NPROBES (MAXDSTS*100L)

int main(int argc, char **argv)
{
	int i, j;
	int exit_status = EXIT_SUCCESS;

	log_init(LOG_EXTRA, "test-seq.log", 1, 1024*1024*16);

	srand48(time(NULL));
	struct seq *s = seq_create(NULL, 0);

	for(i = 0; i < NTESTS; i++) {
		printf("##### test-seq %d of %d #####\n", i, NTESTS);
		int ndsts = MAXDSTS * drand48();
		uint32_t *dsts = malloc(ndsts * sizeof(uint32_t));
		if(!dsts) { perror(NULL); exit(EXIT_FAILURE); }
		double *inc = malloc(ndsts * sizeof(double));
		if(!inc) { perror(NULL); exit(EXIT_FAILURE); }

		double normfactor = 0;
		for(j = 0; j < ndsts; j++) {
			dsts[j] = j;
			inc[j] = drand48();
			normfactor += inc[j];
		}
		for(j = 0; j < ndsts; j++) inc[j] /= normfactor;

		seq_update(s, dsts, inc, ndsts);

		uint64_t *counts = malloc(ndsts * sizeof(uint64_t));
		if(!counts) { perror(NULL); exit(EXIT_FAILURE); }
		memset(counts, 0, ndsts*sizeof(uint64_t));
		for(j = 0; j < NPROBES; j++) {
			/* if(j % MAXDSTS == 0) {
				printf("probe %d/%d\n", j, NPROBES);
			} */
			uint32_t dst = seq_pop(s);
			counts[dst] += 1;
		}
		for(j = 0; j < ndsts; j++) {
			double ratio = (double)counts[j]/NPROBES;
			if(fabs(ratio - inc[j]) > 0.001) {
				printf("round %d, ndsts %d, ", i, ndsts);
				printf("dst %d, ", j);
				printf("ratio %g, inc %g, ", ratio, inc[j]);
				printf("count %ld\n", (long)(counts[j]));
				exit_status = EXIT_FAILURE;
			}
		}
		free(dsts);
		free(inc);
		free(counts);
	}

	seq_destroy(s);

	log_destroy();

	exit(exit_status);
}
