#define _DEFAULT_SOURCE

#include "cps_http.h"
#include "cps_version.h"

#ifdef CPS_HAS_CURL
#include <curl/curl.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int cps_mkdir_p_parent(const char *file_path)
{
	char dir[512];
	size_t n, i;

	if (!file_path || !file_path[0])
		return -1;
	n = strlen(file_path);
	if (n >= sizeof(dir))
		return -1;
	memcpy(dir, file_path, n + 1);
	for (i = n; i > 0; i--) {
		if (dir[i - 1] == '/') {
			dir[i - 1] = '\0';
			break;
		}
	}
	if (i == 0 || !dir[0])
		return 0;

	for (i = 1; dir[i]; i++) {
		if (dir[i] != '/')
			continue;
		dir[i] = '\0';
		if (mkdir(dir, 0755) != 0 && errno != EEXIST)
			return -1;
		dir[i] = '/';
	}
	if (mkdir(dir, 0755) != 0 && errno != EEXIST)
		return -1;
	return 0;
}

#ifdef CPS_HAS_CURL
struct curl_prog {
	cps_http_progress_fn cb;
	void *ud;
};

static int curl_xfer(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
		     curl_off_t ultotal, curl_off_t ulnow)
{
	struct curl_prog *p = clientp;
	(void)ultotal;
	(void)ulnow;
	if (p && p->cb)
		p->cb((unsigned long)dlnow,
		      dltotal > 0 ? (unsigned long)dltotal : 0, "download", p->ud);
	return 0;
}

static int fetch_curl(const char *url, const char *dest_path, const char *tmp_path,
		      cps_http_progress_fn cb, void *ud)
{
	CURL *curl;
	CURLcode rc;
	FILE *f;
	long http = 0;
	struct curl_prog prog = { .cb = cb, .ud = ud };

	curl = curl_easy_init();
	if (!curl)
		return -1;
	f = fopen(tmp_path, "wb");
	if (!f) {
		curl_easy_cleanup(curl);
		return -1;
	}

	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "codeplug-studio/" CPS_VERSION);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
	curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_xfer);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &prog);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 600L);

	rc = curl_easy_perform(curl);
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
	fclose(f);
	curl_easy_cleanup(curl);

	if (rc != CURLE_OK || (http != 0 && (http < 200 || http >= 300))) {
		unlink(tmp_path);
		return -1;
	}
	if (rename(tmp_path, dest_path) != 0) {
		unlink(tmp_path);
		return -1;
	}
	return 0;
}
#endif /* CPS_HAS_CURL */

static int fetch_spawn(const char *url, const char *tmp_path)
{
	pid_t pid;
	int status;

	pid = fork();
	if (pid < 0)
		return -1;
	if (pid == 0) {
		execlp("curl", "curl", "-fsSL", "-A",
		       "codeplug-studio/" CPS_VERSION, "--connect-timeout", "30",
		       "--max-time", "600", "-o", tmp_path, url, (char *)NULL);
		execlp("wget", "wget", "-q",
		       "--user-agent=codeplug-studio/" CPS_VERSION, "-O", tmp_path, url,
		       (char *)NULL);
		_exit(127);
	}
	if (waitpid(pid, &status, 0) < 0)
		return -1;
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		unlink(tmp_path);
		return -1;
	}
	return 0;
}

int cps_http_download(const char *url, const char *dest_path, cps_http_progress_fn cb,
		      void *ud)
{
	char tmp[640];
	int rc = -1;

	if (!url || !url[0] || !dest_path || !dest_path[0])
		return -1;
	if (cps_mkdir_p_parent(dest_path) != 0)
		return -1;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", dest_path) >= (int)sizeof(tmp))
		return -1;
	unlink(tmp);

	if (cb)
		cb(0, 0, "download", ud);

#ifdef CPS_HAS_CURL
	rc = fetch_curl(url, dest_path, tmp, cb, ud);
	if (rc == 0) {
		if (cb)
			cb(1, 1, "done", ud);
		return 0;
	}
	fprintf(stderr, "http: libcurl failed — trying curl/wget\n");
#endif

	rc = fetch_spawn(url, tmp);
	if (rc != 0) {
		fprintf(stderr, "http: download failed for %s\n", url);
		return -1;
	}
	if (rename(tmp, dest_path) != 0) {
		unlink(tmp);
		return -1;
	}
	if (cb)
		cb(1, 1, "done", ud);
	return 0;
}
