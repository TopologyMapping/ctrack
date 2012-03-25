#include <stdlib.h>
#include <string.h>
#include <pcap.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <arpa/inet.h>
#include <sys/resource.h>

#include "demux.h"
#include "log.h"
#include "opts.h"
#include "prober.h"
#include "dtrack.h"

struct dtrack *dt;
struct opts *opts;

void finish(int signal)
{
	/* FIXME TODO commenting this out so we can kill ctrack inside
	 * valgrind and get memory error reports:
	struct sigaction act;
	act.sa_handler = SIG_IGN;
	act.sa_flags = 0;
	if(sigemptyset(&act.sa_mask)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGHUP)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGINT)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGHUP, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGINT, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	 */
	logd(5, "main: caught signal %d\n", signal);
	/* FIXME remove this: */
	log_destroy();
	exit(EXIT_SUCCESS);	
	/* up to here */

	dtrack_destroy(dt);
	demux_destroy();
	opts_destroy(opts);
	log_destroy();
	exit(EXIT_SUCCESS);
}

void wait_forever(void)
{
#ifndef MIPS
	/* signal handling is weird on MIPS */
	struct sigaction act;
	act.sa_handler = finish;
	act.sa_flags = 0;
	if(sigemptyset(&act.sa_mask)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGHUP)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGINT)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGTERM)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGHUP, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGINT, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGTERM, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
#endif

	struct timespec three_years = {86400*365*3, 0};
	nanosleep(&three_years, NULL);
	finish(1);
}


int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "dtrack.log.txt", 1, 65535*128);

	srand48(time(NULL));

	struct rlimit rl = { 2147483648L, 2147483648L };
	if(setrlimit(RLIMIT_AS, &rl)) loge(1, __FILE__, __LINE__);

	opts = opts_parse(argc, argv);
	if(!opts) goto out_usage;

	logd(5, "%s:%d: initialization complete\n", __FILE__, __LINE__);
	if(demux_init(opts->iface)) goto out_opts;
	dt = dtrack_create(opts);
	if(!dt) goto out_opts;

	wait_forever();
	exit(EXIT_SUCCESS);

	out_opts:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	opts_destroy(opts);	
	out_usage:
	opts_usage(argc, argv);
	log_destroy();
	exit(EXIT_FAILURE);
}
