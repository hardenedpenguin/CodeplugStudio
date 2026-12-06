#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "cps_serial.h"

#include "codeplug.h"
#include "image.h"
#include "protocol.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

const struct cps_backend cps_backend_openrtx;

struct orx_priv {
	struct orx_image image;
	char path[128];
	int ftm; /* entered file-transfer mode (needs power cycle) */
};

/* STM32 USB CDC (common OpenRTX runtime) and related adapters. */
static const struct cps_usb_id orx_ids[] = {
	{ 0x0483, 0x5740 }, /* STM32 Virtual COM Port */
	{ 0x1d50, 0x614b }, /* OpenRTX (if assigned) */
	{ 0x1209, 0x0001 }, /* pid.codes test */
};

static struct orx_priv *priv_of(struct cps_session *s)
{
	return s ? (struct orx_priv *)s->priv : NULL;
}

static int path_is_rtxc(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 5 && strcasecmp(path + n - 5, ".rtxc") == 0;
}

static int be_probe(char *dev_out, size_t dev_out_sz)
{
	char *found[8];
	int n = cps_serial_detect(found, 8, orx_ids, sizeof(orx_ids) / sizeof(orx_ids[0]));
	if (n <= 0)
		return -1;
	snprintf(dev_out, dev_out_sz, "%s", found[0]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

static int be_open(struct cps_session **out, const char *device)
{
	char path[128];
	int offline = 0;
	int fd = -1;
	struct cps_session *s;
	struct orx_priv *priv;

	if (device && strcmp(device, "-") == 0)
		offline = 1;

	if (!offline) {
		if (!device || !device[0]) {
			if (be_probe(path, sizeof(path)) != 0)
				return -1;
			device = path;
		}
		fd = cps_serial_open(device, ORX_BAUD);
		if (fd < 0)
			return -1;
	}

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		if (fd >= 0)
			close(fd);
		return -1;
	}
	orx_image_init(&priv->image);
	s->backend = &cps_backend_openrtx;
	s->fd = fd;
	s->priv = priv;
	if (device && !offline)
		snprintf(priv->path, sizeof(priv->path), "%s", device);
	*out = s;
	return 0;
}

static void be_close(struct cps_session *s)
{
	struct orx_priv *priv = priv_of(s);
	if (!s)
		return;
	if (s->fd >= 0)
		close(s->fd);
	if (priv) {
		orx_image_clear(&priv->image);
		free(priv);
	}
	free(s);
}

static int be_connect(struct cps_session *s, const char *device)
{
	struct orx_priv *priv = priv_of(s);
	char path[128];
	int fd;

	if (!s || !priv)
		return -1;
	if (!device || !device[0]) {
		if (be_probe(path, sizeof(path)) != 0)
			return -1;
		device = path;
	}
	fd = cps_serial_open(device, ORX_BAUD);
	if (fd < 0)
		return -1;
	if (s->fd >= 0)
		close(s->fd);
	s->fd = fd;
	snprintf(priv->path, sizeof(priv->path), "%s", device);
	return 0;
}

static int be_identify(struct cps_session *s, struct cps_identity *id)
{
	struct orx_priv *priv = priv_of(s);
	char info[32];

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->backend_id, sizeof(id->backend_id), "openrtx");
	snprintf(id->vendor, sizeof(id->vendor), "OpenRTX");

	if (s->fd >= 0 && orx_cat_info(s->fd, info, sizeof(info)) == 0 && info[0]) {
		snprintf(id->model, sizeof(id->model), "%s", info);
		if (priv)
			snprintf(priv->image.radio_id, sizeof(priv->image.radio_id), "%s",
				 info);
		return 0;
	}
	if (priv && orx_image_valid(&priv->image)) {
		uint16_t ver = orx_u16_le(priv->image.data + 8);
		snprintf(id->model, sizeof(id->model), "OBCF .rtxc");
		snprintf(id->firmware, sizeof(id->firmware), "v%u.%u",
			 (unsigned)(ver >> 8), (unsigned)(ver & 0xff));
		return 0;
	}
	snprintf(id->model, sizeof(id->model), "OpenRTX");
	return 0;
}

static int be_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct orx_priv *priv = priv_of(s);
	struct orx_meminfo mems[8];
	size_t nmem = 0;
	uint8_t *data = NULL;
	size_t size = 0;

	if (!priv || s->fd < 0)
		return -1;
	if (orx_fmp_meminfo(s->fd, mems, 8, &nmem) != 0 || nmem == 0)
		return -1;
	if (orx_cat_ftm(s->fd) != 0)
		return -1;
	priv->ftm = 1;
	if (orx_fmp_dump(s->fd, 0, mems[0].size, &data, &size, cb, ud) != 0)
		return -1;
	if (orx_image_set(&priv->image, data, size) != 0) {
		free(data);
		return -1;
	}
	free(data);
	return 0;
}

static int be_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct orx_priv *priv = priv_of(s);
	struct orx_meminfo mems[8];
	size_t nmem = 0;

	if (!priv || !priv->image.have || s->fd < 0)
		return -1;
	if (orx_fmp_meminfo(s->fd, mems, 8, &nmem) != 0 || nmem == 0)
		return -1;
	if (priv->image.size != mems[0].size)
		return -1;
	if (!priv->ftm) {
		if (orx_cat_ftm(s->fd) != 0)
			return -1;
		priv->ftm = 1;
	}
	return orx_fmp_flash(s->fd, 0, priv->image.data, priv->image.size, cb, ud);
}

static int be_import_file(struct cps_session *s, const char *path)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || !path)
		return -1;
	if (orx_image_load_file(&priv->image, path) == 0)
		return 0;
	/* Allow starting a new OBCF codeplug by opening a missing .rtxc path. */
	if (path_is_rtxc(path))
		return orx_image_make_empty(&priv->image);
	return -1;
}

static int be_export_file(struct cps_session *s, const char *path)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || !path)
		return -1;
	if (!priv->image.have) {
		if (path_is_rtxc(path) && orx_image_make_empty(&priv->image) != 0)
			return -1;
		if (!priv->image.have)
			return -1;
	}
	return orx_image_save_file(&priv->image, path);
}

static int be_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No OpenRTX image loaded");
		return 0;
	}
	(void)s;
	return 1;
}

static int be_list_channels(struct cps_session *s, struct cps_channel *out, size_t cap)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv || !orx_image_valid(&priv->image))
		return 0;
	return orx_list_channels(&priv->image, out, cap);
}

static int be_get_channel(struct cps_session *s, int number, struct cps_channel *out)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_get_channel(&priv->image, number, out);
}

static int be_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_channel(&priv->image, in);
}

static int be_list_contacts(struct cps_session *s, struct cps_contact *out, size_t cap)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv || !orx_image_valid(&priv->image))
		return 0;
	return orx_list_contacts(&priv->image, out, cap);
}

static int be_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_contact(&priv->image, in);
}

static int be_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv || !orx_image_valid(&priv->image))
		return 0;
	return orx_list_zones(&priv->image, out, cap);
}

static int be_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_get_zone(&priv->image, number, out);
}

static int be_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_zone(&priv->image, in);
}

const struct cps_backend cps_backend_openrtx = {
	.id = "openrtx",
	.display_name = "OpenRTX (rtxlink / .rtxc)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR | CPS_CAP_CONTACTS |
			CPS_CAP_ZONES,
	.probe = be_probe,
	.open = be_open,
	.close = be_close,
	.connect = be_connect,
	.identify = be_identify,
	.read_all = be_read_all,
	.write_all = be_write_all,
	.import_file = be_import_file,
	.export_file = be_export_file,
	.write_allowed = be_write_allowed,
	.list_channels = be_list_channels,
	.get_channel = be_get_channel,
	.put_channel = be_put_channel,
	.list_contacts = be_list_contacts,
	.put_contact = be_put_contact,
	.list_zones = be_list_zones,
	.get_zone = be_get_zone,
	.put_zone = be_put_zone,
};
