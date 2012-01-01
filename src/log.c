#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#include <arpa/inet.h>

#include "log.h"

#define CYCLIC_LINEBUF 4096

/*****************************************************************************
 * cyclic struct and function declarations
 ****************************************************************************/
struct cyclic {
	char *basename;
	unsigned nbackups;
	unsigned maxsize;
	FILE *file;
	pthread_mutex_t mutex;
	pthread_mutex_t global;
};

static struct cyclic * cyc_init(const char *basename, unsigned nbackups,
		unsigned maxsize);
static void cyc_destroy(struct cyclic *cyc);

static void cyc_printf(struct cyclic *cyc, const char *fmt, ...);
static void cyc_vprintf(struct cyclic *cyc, const char *fmt, va_list ap);
static void cyc_flush(struct cyclic *cyc);
static void cyc_openfile(struct cyclic *cyc);

static void cyc_exit(char *file, int line);

/*****************************************************************************
 * static variables
 ****************************************************************************/
static unsigned log_verbosity = 0;
static struct cyclic *cyc = NULL;

/*****************************************************************************
 * public function implementations
 ****************************************************************************/
void log_init(unsigned verbosity, const char *path,
		unsigned nbackups, unsigned maxsize) 
{
	if(cyc) return;
	log_verbosity = verbosity;
	cyc = cyc_init(path, nbackups, maxsize);
	cyc_printf(cyc, "[log] start.\n");
}

void log_destroy(void) 
{
	if(!cyc) return;
	log_verbosity = 0;
	cyc_printf(cyc, "[log] end.\n");
	cyc_destroy(cyc);
	cyc = NULL;
	return;
}

void log_flush(void) 
{
	cyc_flush(cyc);
}

void logd(unsigned int verbosity, const char *fmt, ...) 
{
	va_list ap;
	if(verbosity > log_verbosity) return;
	va_start(ap,fmt);
	cyc_vprintf(cyc, fmt, ap);
	va_end(ap);
}

void loge(unsigned verbosity, const char *file, int lineno) 
{
	if(verbosity > log_verbosity) return;
	if(!errno) return;
	cyc_printf(cyc, "%s:%d: strerror: %s\n", file, lineno, strerror(errno));
	errno = 0;
}

void logea(const char *file, int lineno, const char *msg)
{
	int myerrno = errno;
	cyc_printf(cyc, "%s:%d: aborting\n", file, lineno);
	if(msg) cyc_printf(cyc, "%s:%d: %s\n", file, lineno, msg);
	errno = myerrno;
	loge(0, file, lineno);
	abort();
}

void logip(unsigned verbosity, uint32_t ip)
{
	char addr[INET_ADDRSTRLEN];
	if(verbosity > log_verbosity) return;
	if(!inet_ntop(AF_INET, &ip, addr, INET_ADDRSTRLEN)) {
		cyc_printf(cyc, "[%s error: %s]", __func__, strerror(errno));
		return;
	}	
	cyc_printf(cyc, "%s", addr);
}

int log_true(unsigned verbosity)
{
	return verbosity <= log_verbosity;
}

void log_lock(void)
{
	pthread_mutex_lock(&cyc->global);
}

void log_unlock(void)
{
	pthread_mutex_unlock(&cyc->global);
}

/*****************************************************************************
 * cyclic function implementations
 ****************************************************************************/
static struct cyclic * 
cyc_init(const char *basename, unsigned nbackups, unsigned maxsize)
{
	struct cyclic *cyc;
	cyc = (struct cyclic *)malloc(sizeof(struct cyclic));
	if(!cyc) cyc_exit(__FILE__, __LINE__);
	cyc->basename = strdup(basename);
	cyc->nbackups = nbackups;
	cyc->maxsize = maxsize;
	cyc->file = NULL;
	if(pthread_mutex_init(&(cyc->mutex), NULL)) cyc_exit(__FILE__, __LINE__);
	if(pthread_mutex_init(&(cyc->global), NULL)) cyc_exit(__FILE__, __LINE__);
	cyc_openfile(cyc);
	return cyc;
}

static void cyc_destroy(struct cyclic *cyc)
{
	if(cyc->file) fclose(cyc->file);
	pthread_mutex_destroy(&(cyc->mutex));
	pthread_mutex_destroy(&(cyc->global));
	free(cyc->basename);
	free(cyc);
}

static void cyc_printf(struct cyclic *cyc, const char *fmt, ...)
{
	char line[CYCLIC_LINEBUF];
	va_list ap;
	va_start(ap,fmt);
	if(!cyc->file) return;
	pthread_mutex_lock(&cyc->mutex);
	if(ftell(cyc->file) > cyc->maxsize) {
		cyc_openfile(cyc);
	}
	vsnprintf(line, CYCLIC_LINEBUF, fmt, ap);
	fprintf(cyc->file, line);
	fflush(cyc->file);
	pthread_mutex_unlock(&cyc->mutex);
	va_end(ap);
}

static void cyc_vprintf(struct cyclic *cyc, const char *fmt, va_list ap)
{
	char line[CYCLIC_LINEBUF];
	if(!cyc->file) return;
	pthread_mutex_lock(&cyc->mutex);
	if(ftell(cyc->file) > cyc->maxsize) {
		cyc_openfile(cyc);
	}
	vsnprintf(line, CYCLIC_LINEBUF, fmt, ap);
	fprintf(cyc->file, line);
	fflush(cyc->file);
	pthread_mutex_unlock(&cyc->mutex);
}

static void cyc_flush(struct cyclic *cyc)
{
	pthread_mutex_lock(&cyc->mutex);
	if(!cyc->file) return;
	fflush(cyc->file);
	pthread_mutex_unlock(&cyc->mutex);
}

static void cyc_openfile(struct cyclic *cyc)
{
	int bufsz = strlen(cyc->basename) + 80;
	char *fname = malloc(bufsz);
	if(!fname) cyc_exit(__FILE__, __LINE__);

	int i;
	if(cyc->file) fclose(cyc->file);
	for(i = cyc->nbackups - 2; i >= 0; i--) {
		fname[0] = '\0';
		sprintf(fname, "%s.%d", cyc->basename, i);
		if(access(fname, F_OK)) continue;
		char *fnew = malloc(bufsz);
		if(!fnew) cyc_exit(__FILE__, __LINE__);
		fnew[0] = '\0';
		sprintf(fnew, "%s.%d", cyc->basename, i+1);
		rename(fname, fnew);
		free(fnew);
	}
	fname[0] = '\0';
	sprintf(fname, "%s.0", cyc->basename);
	cyc->file = fopen(fname, "w");
	free(fname);
	if(!cyc->file || setvbuf(cyc->file, NULL, _IOLBF, 0)) {
		cyc_exit(__FILE__, __LINE__);
	}
}

static void cyc_exit(char *file, int line) {
	perror(NULL);
	fprintf(stderr, "%s:%d: exiting\n", file, line);
	exit(EXIT_FAILURE);
}
