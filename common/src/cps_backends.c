#include "cps_backend.h"

#include <string.h>

extern const struct cps_backend cps_backend_anytone;
extern const struct cps_backend cps_backend_nicfw;

static const struct cps_backend *const g_backends[] = {
	&cps_backend_anytone,
	&cps_backend_nicfw,
	NULL,
};

const struct cps_backend *const *cps_backends(void)
{
	return g_backends;
}

const struct cps_backend *cps_backend_find(const char *id)
{
	if (!id)
		return NULL;
	for (const struct cps_backend *const *p = g_backends; *p; p++) {
		if (strcmp((*p)->id, id) == 0)
			return *p;
	}
	return NULL;
}

const struct cps_backend *cps_backend_autodetect(char *dev_out, size_t dev_out_sz)
{
	for (const struct cps_backend *const *p = g_backends; *p; p++) {
		struct cps_session *s = NULL;
		struct cps_identity id;

		if (!(*p)->probe || !(*p)->open || !(*p)->close)
			continue;
		if ((*p)->probe(dev_out, dev_out_sz) != 0)
			continue;
		/* USB ID match alone is not enough when multiple cables are present —
		 * confirm the radio answers identify/ping before claiming it. */
		if ((*p)->open(&s, dev_out) != 0)
			continue;
		if ((*p)->identify && (*p)->identify(s, &id) == 0) {
			(*p)->close(s);
			return *p;
		}
		(*p)->close(s);
	}
	return NULL;
}
