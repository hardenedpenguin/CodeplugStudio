#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const struct cps_backend cps_backend_anytone;

/* Anytone USB CDC ACM IDs (from qdmr / AnyTone_CPS). */
static const struct cps_usb_id at_ids[] = {
	{ 0x28e9, 0x018a }, /* GD32 handhelds */
	{ 0x2e3c, 0x5740 }, /* STM32 / some D578 */
};

static int at_probe(char *dev_out, size_t dev_out_sz)
{
	char *found[8];
	int n = cps_serial_detect(found, 8, at_ids, sizeof(at_ids) / sizeof(at_ids[0]));
	if (n <= 0)
		return -1;
	snprintf(dev_out, dev_out_sz, "%s", found[0]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

static int at_open(struct cps_session **out, const char *device)
{
	char path[128];
	if (!device || !device[0]) {
		if (at_probe(path, sizeof(path)) != 0)
			return -1;
		device = path;
	}
	/* Baud ignored on ACM; 115200 matches AnyTone_CPS. */
	int fd = cps_serial_open(device, 115200);
	if (fd < 0)
		return -1;
	struct cps_session *s = calloc(1, sizeof(*s));
	if (!s) {
		cps_serial_close(fd);
		return -1;
	}
	s->backend = &cps_backend_anytone;
	s->fd = fd;
	*out = s;
	return 0;
}

static void at_close(struct cps_session *s)
{
	if (!s)
		return;
	cps_serial_close(s->fd);
	free(s->priv);
	free(s);
}

static int at_identify(struct cps_session *s, struct cps_identity *id)
{
	(void)s;
	if (!id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Anytone");
	snprintf(id->model, sizeof(id->model), "(pending)");
	snprintf(id->firmware, sizeof(id->firmware), "%s", "");
	snprintf(id->backend_id, sizeof(id->backend_id), "anytone");
	/* Full PROGRAM/Identify wire protocol lands with the ported core. */
	return 0;
}

static int at_nyi(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	(void)s;
	(void)cb;
	(void)ud;
	return -1;
}

static int at_file_nyi(struct cps_session *s, const char *path)
{
	(void)s;
	(void)path;
	return -1;
}

static int at_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	(void)s;
	if (err && err_sz)
		snprintf(err, err_sz, "anytone write not implemented yet");
	return -1;
}

const struct cps_backend cps_backend_anytone = {
	.id = "anytone",
	.display_name = "Anytone D878UV / D878UV II / D578UV",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RADIO_IDS | CPS_CAP_APRS,
	.probe = at_probe,
	.open = at_open,
	.close = at_close,
	.identify = at_identify,
	.read_all = at_nyi,
	.write_all = at_nyi,
	.import_file = at_file_nyi,
	.export_file = at_file_nyi,
	.write_allowed = at_write_allowed,
};
