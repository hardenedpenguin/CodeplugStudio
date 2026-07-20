#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const struct cps_backend cps_backend_nicfw;

/* TIDRADIO TD-H3 / nicFW USB-serial adapters. */
static const struct cps_usb_id nf_ids[] = {
	{ 0x1a86, 0x7523 }, /* CH340 */
	{ 0x1a86, 0x5523 }, /* CH341 */
	{ 0x10c4, 0xea60 }, /* CP210x */
	{ 0x0403, 0x6001 }, /* FT232 */
};

static int nf_probe(char *dev_out, size_t dev_out_sz)
{
	char *found[8];
	int n = cps_serial_detect(found, 8, nf_ids, sizeof(nf_ids) / sizeof(nf_ids[0]));
	if (n <= 0)
		return -1;
	snprintf(dev_out, dev_out_sz, "%s", found[0]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

static int nf_open(struct cps_session **out, const char *device)
{
	char path[128];
	if (!device || !device[0]) {
		if (nf_probe(path, sizeof(path)) != 0)
			return -1;
		device = path;
	}
	int fd = cps_serial_open(device, 38400);
	if (fd < 0)
		return -1;
	struct cps_session *s = calloc(1, sizeof(*s));
	if (!s) {
		cps_serial_close(fd);
		return -1;
	}
	s->backend = &cps_backend_nicfw;
	s->fd = fd;
	*out = s;
	return 0;
}

static void nf_close(struct cps_session *s)
{
	if (!s)
		return;
	cps_serial_close(s->fd);
	free(s->priv);
	free(s);
}

static int nf_identify(struct cps_session *s, struct cps_identity *id)
{
	(void)s;
	if (!id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "TIDRADIO");
	snprintf(id->model, sizeof(id->model), "TD-H3 (nicFW)");
	snprintf(id->firmware, sizeof(id->firmware), "(pending)");
	snprintf(id->backend_id, sizeof(id->backend_id), "nicfw");
	return 0;
}

static int nf_nyi(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	(void)s;
	(void)cb;
	(void)ud;
	return -1;
}

static int nf_file_nyi(struct cps_session *s, const char *path)
{
	(void)s;
	(void)path;
	return -1;
}

static int nf_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	(void)s;
	if (err && err_sz)
		snprintf(err, err_sz, "nicfw write not implemented yet");
	return -1;
}

const struct cps_backend cps_backend_nicfw = {
	.id = "nicfw",
	.display_name = "TIDRADIO TD-H3 (nicFW)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_SETTINGS |
			CPS_CAP_BAND_PLANS | CPS_CAP_POWER_TABLES |
			CPS_CAP_SCAN_LISTS,
	.probe = nf_probe,
	.open = nf_open,
	.close = nf_close,
	.identify = nf_identify,
	.read_all = nf_nyi,
	.write_all = nf_nyi,
	.import_file = nf_file_nyi,
	.export_file = nf_file_nyi,
	.write_allowed = nf_write_allowed,
};
