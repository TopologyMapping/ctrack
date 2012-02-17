#include <config.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "curlpost.h"

#ifdef HAVE_LIBCURL
#include <curl/curl.h>

static size_t curlcb(void *buf, size_t size, size_t nmemb, void *data)
{
	char *str;
	str = (char *)malloc(size*nmemb + 1);
	strncpy(str, (char *)buf, size*nmemb);
	str[size*nmemb] = '\0';
	logd(LOG_EXTRA, "received from curl: %s\n", (char *)buf);
	free(str);
	return size*nmemb;
}

int curl_post(const char *url, const char *data)
{
	char errbuf[CURL_ERROR_SIZE];
	CURL* handle = NULL;
	struct curl_slist *hdrs = NULL;

	logd(LOG_EXTRA, "initializing curl handle\n");
	handle = curl_easy_init();
	if(handle == NULL) goto out;
	if(curl_easy_setopt(handle, CURLOPT_ERRORBUFFER, errbuf))
		goto out_handle;
	if(curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, curlcb))
		goto out_handle;

	logd(LOG_EXTRA, "initializing curl headers\n");
	hdrs = curl_slist_append(hdrs, "Content-Type: text/plain");
	if(hdrs == NULL) goto out_handle;
	if(curl_easy_setopt(handle, CURLOPT_HTTPHEADER, hdrs))
		goto out_headers;

	if(curl_easy_setopt(handle, CURLOPT_URL, url))
		goto out_headers;
	if(curl_easy_setopt(handle, CURLOPT_POSTFIELDS, data))
		goto out_headers;
	if(curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE, strlen(data)))
		goto out_headers;
	if(curl_easy_perform(handle))
		goto out_headers;

	curl_slist_free_all(hdrs);
	curl_easy_cleanup(handle);

	return 0;

	out_headers:
	logd(LOG_DEBUG, "%s error in curl_easy_setopt: %s", __func__, errbuf);
	curl_slist_free_all(hdrs);
	hdrs = NULL;
	out_handle:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	curl_easy_cleanup(handle);
	handle = NULL;
	out:
	loge(LOG_DEBUG, __FILE__, __LINE__);
	return -1;
}
#endif

#ifndef HAVE_LIBCURL
int curl_post(const char *url, const char *data)
{
	logd(LOG_INFO, "%s: libcurl is disabled.\n", __func__);
	return 0;
}
#endif

