/* Small HTTP GET helper for radioid / BrandMeister downloads. */
#ifndef CPS_HTTP_H
#define CPS_HTTP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*cps_http_progress_fn)(unsigned long done, unsigned long total,
				    const char *msg, void *ud);

/* Create parent directories of file_path. Returns 0 on success. */
int cps_mkdir_p_parent(const char *file_path);

/*
 * Download url to dest_path (atomic .tmp + rename).
 * Uses libcurl when built with CPS_HAS_CURL, else curl/wget.
 */
int cps_http_download(const char *url, const char *dest_path,
		      cps_http_progress_fn cb, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* CPS_HTTP_H */
