#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "log.h"

#define LOCK_FILE_PATH "file.lock"

void flock_destroy(int fd) {
// unlocks the .lock file

	flock(fd, LOCK_UN);

	int errsv = errno;

	if (errsv == 0) logd(5, "lock.c:flock_destroy: successfully unlocked");

	else loge(LOG_DEBUG, "lock.c:flock_destroy: error when unlocking", __LINE__);
}

int flock_create(int fd){
// returns 0 for an error when opening the file or when file is already locked
// returns 1 in case of sucessful locking

	if (fd == -1) { 
	  loge(LOG_DEBUG, "error opening file\n", __LINE__);
	  return 0;
	}

	int lock = flock(fd, LOCK_EX | LOCK_NB);
	// LOCK_EX because only one instance of ctrack can run at a time
	// LOCK_NB because we just want ctrack to check if the .lock file has already been locked
	
	if (lock == 0) {

		logd(5, "file successfully locked.\n");
		return 1;

	} else {

		loge(LOG_DEBUG, "Error when locking... errno: %s\n", __LINE__);

		return 0;
	}

	return 0;
}