#ifndef __LOG_HEADER__
#define __LOG_HEADER__

#include <inttypes.h>

#define LOG_FATAL 1
#define LOG_DEBUG 5
#define LOG_WARN 50
#define LOG_INFO 100
#define LOG_EXTRA 1000

/* returns 0 on success, 1 otherwise */
void log_init(unsigned verbosity, const char *path, unsigned nbackups,
		unsigned filesize);

void log_destroy(void);

/* writes the log file to disk */
void log_flush(void);

/* fmt and ... work like in printf */
void logd(unsigned verbosity, const char *fmt, ...);

/* if ernno is set, prints the file name and line number */
void loge(unsigned verbosity, const char *file, int lineno);

/* if ernno is set, prints the file name and line number, then abort() */
void logea(const char *file, int lineno, const char *msg);

/* logs just the ip passed as parameter */
void logip(unsigned verbosity, uint32_t ip);

/* returns 1 if verbosity would result in messages being printed. */
int log_true(unsigned verbosity);

void log_lock(void);
void log_unlock(void);

#endif
