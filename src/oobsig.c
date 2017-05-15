#include "oobsig.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <sys/types.h>
#include <sys/socket.h>

#include "log.h"


static void * oobsig_thread(void *data);
static char * oobsig_recv_str(int sock);


/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct oobsh * oobsig_create(const struct opts *opts,/*{{{*/
		void (*signal_cb)(uint32_t dst, void *data),
		void *cb_data)
{
	struct oobsh *sh = malloc(sizeof(*sh));
	if(!sh) logea(__FILE__, __LINE__, NULL);

	if(!opts->signals_source) {
		sh->sock = -1;
		sh->signal_cb = NULL;
		sh->cb_data = NULL;
		return sh;
	}

	char addr[32];
	unsigned port;
	struct sockaddr_in sin;
	int r;

	r = sscanf(opts->signals_source, "%24s:%u", addr, &port);
	if(r < 2) goto out_source;
	r = inet_pton(AF_INET, addr, &(sin.sin_addr));
	if(r != 1) goto out_source;
	if(port > UINT16_MAX) goto out_source;
	sin.sin_family = AF_INET;
	sin.sin_port = htons(port);

	sh->sock = socket(AF_INET, SOCK_STREAM, 0);
	if(sh->sock == -1) logea(__FILE__, __LINE__, NULL);
	
	r = connect(sh->sock, (struct sockaddr *)&sin, sizeof(sin));
	if(r == -1) logea(__FILE__, __LINE__, __func__);

	if(pthread_create(&sh->thread, NULL, oobsig_thread, sh))
		goto out_socket;
	
	return sh;

	out_socket:
	loge(LOG_FATAL, __FILE__, __LINE__);
	close(sh->sock);
	out_source:
	loge(LOG_FATAL, __FILE__, __LINE__);
	logd(LOG_FATAL, "%s: invalid socket spec: %s", __func__,
			opts->signals_source);
	free(sh);
	logea(__FILE__, __LINE__, NULL);
}/*}}}*/

void oobsig_destroy(struct oobsh *sh)/*{{{*/
{
	if(sh->sock != -1) {
		int i;
		void *r;
		if(pthread_cancel(sh->thread))
			loge(LOG_FATAL, __FILE__, __LINE__);
		shutdown(sh->sock, SHUT_RDWR);
		close(sh->sock);
		i = pthread_join(sh->thread, &r);
		if(i || r != PTHREAD_CANCELED) {
			logd(5, "%s join(%s) ret(%p)\n", __func__,
					strerror(errno), r);
		}
	}
	free(sh);
}/*}}}*/

void oobsig_update_path(struct oobsh *sh, const struct path *p)/*{{{*/
{
	if(sh->sock == -1) return;
	char *pathstr = path_tostr(p);
	send(sh->sock, pathstr, strlen(pathstr)+1, 0);
	free(pathstr);
}/*}}}*/

/*****************************************************************************
 * static implementations
 ****************************************************************************/
static void * oobsig_thread(void *data)/*{{{*/
{
	struct oobsh *sh = (struct oobsh *)data;
	while(1) {
		char *str = oobsig_recv_str(sh->sock);
		if(str == NULL) goto out_null;

		uint32_t dst;
		int r = inet_pton(AF_INET, str, &dst);
		if(r != 1) {
			logd(LOG_WARN, "%s: invalid dst [%s]\n",
					__func__, str);
			continue;
		}

		sh->signal_cb(dst, sh->cb_data);
	}
	pthread_exit(0);

	out_null:
	loge(LOG_FATAL, __FILE__, __LINE__);
	logd(LOG_FATAL, "%s: terminating prematurely\n", __func__);
	pthread_exit(0);
}/*}}}*/

static char * oobsig_recv_str(int sock) {/*{{{*/
	const size_t BUFSZ = 256;
	char buf[BUFSZ];
	size_t pos = 0;
	memset(buf, 'z', BUFSZ);
	while(buf[pos] != '\0') {
		ssize_t s = recv(sock, buf+pos, 1, MSG_WAITALL);
		if(s != 1) goto out_sock;
		if(pos == BUFSZ) pos = BUFSZ-1;
	}
	logd(LOG_EXTRA, "%s: pos %zd [%s]", __func__, pos, buf);
	return strdup(buf);

	out_sock:
	loge(LOG_FATAL, __FILE__, __LINE__);
	return NULL;
}/*}}}*/

