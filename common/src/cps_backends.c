#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "cps_serial.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern const struct cps_backend cps_backend_anytone;
extern const struct cps_backend cps_backend_nicfw;
extern const struct cps_backend cps_backend_tyt;
extern const struct cps_backend cps_backend_radioddity;
extern const struct cps_backend cps_backend_radiofoundry;
extern const struct cps_backend cps_backend_opengd77;
extern const struct cps_backend cps_backend_dm32uv;
extern const struct cps_backend cps_backend_gd73;
extern const struct cps_backend cps_backend_dr1801uv;
extern const struct cps_backend cps_backend_openrtx;

static const struct cps_backend *const g_backends[] = {
	&cps_backend_anytone,
	&cps_backend_nicfw,
	&cps_backend_tyt,
	&cps_backend_radioddity,
	&cps_backend_radiofoundry, /* before opengd77: same VID/PID 1fc9:0094 */
	&cps_backend_opengd77,
	&cps_backend_dm32uv,
	&cps_backend_gd73,
	&cps_backend_dr1801uv,
	&cps_backend_openrtx,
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

/* After PROGRAM/END, AnyTone drops the USB ACM until reboot completes. */
static void anytone_wait_reconnect(const struct cps_backend *b, char *dev_out,
				   size_t dev_out_sz)
{
	int saw_gone = 0;

	if (!b || strcmp(b->id, "anytone") != 0)
		return;

	for (int i = 0; i < 60; i++) {
		if (!b->probe || b->probe(dev_out, dev_out_sz) != 0) {
			saw_gone = 1;
			break;
		}
		usleep(100000);
	}
	if (!saw_gone)
		usleep(2000000);

	for (int i = 0; i < 150; i++) {
		if (b->probe && b->probe(dev_out, dev_out_sz) == 0 &&
		    cps_serial_wait_device(dev_out, 500) == 0) {
			usleep(750000);
			return;
		}
		usleep(200000);
	}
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

		/*
		 * AnyTone USB IDs are unique to the radio CPS interface, but
		 * identify() enters program mode and END reboots the handheld —
		 * which races the following open/read. Trust probe for anytone.
		 *
		 * TYT DFU (0483:df11) is likewise unique while in program mode;
		 * open() already identifies — trust probe.
		 *
		 * Radioddity HID (15a2:0073) is unique to GD-77 / RD-5R CPS.
		 * OpenGD77 / RadioFoundry share VID/PID 1fc9:0094; probes split on
		 * USB product string. GD-73 C7000 bulk (1206:0227) is unique.
		 *
		 * nicFW shares common FTDI/CH340 IDs with other gadgets, so still
		 * confirm with ping/identify.
		 */
		if (strcmp((*p)->id, "anytone") == 0 || strcmp((*p)->id, "tyt") == 0 ||
		    strcmp((*p)->id, "radioddity") == 0 ||
		    strcmp((*p)->id, "radiofoundry") == 0 ||
		    strcmp((*p)->id, "opengd77") == 0 ||
		    strcmp((*p)->id, "gd73") == 0)
			return *p;

		if ((*p)->open(&s, dev_out) != 0)
			continue;
		if ((*p)->identify && (*p)->identify(s, &id) == 0) {
			(*p)->close(s);
			anytone_wait_reconnect(*p, dev_out, dev_out_sz);
			return *p;
		}
		(*p)->close(s);
	}
	return NULL;
}
