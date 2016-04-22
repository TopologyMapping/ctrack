#include <stdlib.h>
#include <string.h>
#include <pcap.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <arpa/inet.h>
#include <sys/resource.h>
#include <sys/file.h>
#include <unistd.h>
#include <fcntl.h>

#include "demux.h"
#include "log.h"
#include "opts.h"
#include "prober.h"
#include "dtrack.h"

struct dtrack *dt;
struct opts *opts;

void finish(int signal)
{
	struct sigaction act;
	act.sa_handler = SIG_IGN;
	act.sa_flags = 0;
	if(sigemptyset(&act.sa_mask)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGHUP)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaddset(&act.sa_mask, SIGINT)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGHUP, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	if(sigaction(SIGINT, &act, NULL)) loge(LOG_DEBUG, __FILE__, __LINE__);
	logd(5, "main: caught signal %d\n", signal);
	dtrack_destroy(dt);
	demux_destroy();
	flock(opts->lockfile_fd, LOCK_UN);
	close(opts->lockfile_fd);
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
	log_init(LOG_EXTRA, "dtrack.log.txt", 1, 1024*1024*128);
	logd(LOG_INFO, "ctrack v1.4\n");

	srand48(time(NULL));

	/* struct rlimit rl = { 2147483648L, 2147483648L }; */
	/* if(setrlimit(RLIMIT_AS, &rl)) loge(1, __FILE__, __LINE__); */

	opts = opts_parse(argc, argv);
	if(!opts) goto out_usage;

<<<<<<< HEAD
	opts->lockfile_fd = open(opts->lockfile_path, O_RDWR | O_CREAT, 0600);
	if(opts->lockfile_fd < 0) goto out_opts;
=======
	opts->lockfile_fd = open(opts->lockfile_path, O_RDWR | O_CREAT, 0400);
	if(!opts->lockfile_fd) goto out_opts;
>>>>>>> 4b238f9... Updated: include -I (transaction id), changes in order to use less memory, inclusion of a budget for overlap feature
	if(flock(opts->lockfile_fd, LOCK_EX | LOCK_NB)) goto out_file;

	logd(5, "%s:%d: initialization complete\n", __FILE__, __LINE__);
	if(demux_init(opts->iface)) goto out_unlock;
	dt = dtrack_create(opts);
	if(!dt) goto out_demux;

	wait_forever();
	exit(EXIT_SUCCESS);

	out_demux:
	demux_destroy();
	out_unlock:
	flock(opts->lockfile_fd, LOCK_UN);
	out_file:
	loge(LOG_FATAL, __FILE__, __LINE__);
	close(opts->lockfile_fd);
	out_opts:
	loge(LOG_FATAL, __FILE__, __LINE__);
	opts_destroy(opts);
	out_usage:
	opts_usage(argc, argv);
	log_destroy();
	exit(EXIT_FAILURE);
}
