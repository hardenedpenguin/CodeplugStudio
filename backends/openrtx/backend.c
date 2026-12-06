#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "cps_serial.h"

#include "backup.h"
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
	struct orx_image cps; /* OBCF .rtxc for editors */
	struct orx_backup backup; /* multi-mem ORXM archive */
	char path[128];
	int ftm; /* entered file-transfer mode (needs power cycle) */
};

/* STM32 USB CDC (common OpenRTX runtime) and related adapters. */
static const struct cps_usb_id orx_ids[] = {
	{ 0x0483, 0x5740 }, /* STM32 Virtual COM Port */
	{ 0x1d50, 0x614b }, /* OpenRTX (if assigned) */
	{ 0x1209, 0x0001 }, /* pid.codes test */
};

/* Common filesystem paths to try for portable .rtxc codeplugs. */
static const char *const rtxc_paths[] = {
	"/codeplug.rtxc",
	"/cps.rtxc",
	"/openrtx.rtxc",
	"codeplug.rtxc",
	NULL,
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

static int path_is_orxcp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 6 && strcasecmp(path + n - 6, ".orxcp") == 0;
}

static int ensure_ftm(struct orx_priv *priv, int fd)
{
	if (priv->ftm)
		return 0;
	if (orx_cat_ftm(fd) != 0)
		return -1;
	priv->ftm = 1;
	return 0;
}

static void sync_cps_from_backup(struct orx_priv *priv)
{
	const uint8_t *data = NULL;
	size_t size = 0;

	if (orx_backup_find_rtxc(&priv->backup, &data, &size) == 0)
		(void)orx_image_set(&priv->cps, data, size);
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
	orx_image_init(&priv->cps);
	orx_backup_init(&priv->backup);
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
		orx_image_clear(&priv->cps);
		orx_backup_clear(&priv->backup);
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
	priv->ftm = 0;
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
		if (priv) {
			snprintf(priv->cps.radio_id, sizeof(priv->cps.radio_id), "%s", info);
			snprintf(priv->backup.radio_id, sizeof(priv->backup.radio_id), "%s",
				 info);
		}
		return 0;
	}
	if (priv && orx_image_valid(&priv->cps)) {
		uint16_t ver = orx_u16_le(priv->cps.data + 8);
		snprintf(id->model, sizeof(id->model), "OBCF .rtxc");
		snprintf(id->firmware, sizeof(id->firmware), "v%u.%u",
			 (unsigned)(ver >> 8), (unsigned)(ver & 0xff));
		return 0;
	}
	if (priv && priv->backup.have) {
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->backup.radio_id[0] ? priv->backup.radio_id : "ORXM backup");
		snprintf(id->firmware, sizeof(id->firmware), "%zu mem", priv->backup.nmem);
		return 0;
	}
	snprintf(id->model, sizeof(id->model), "OpenRTX");
	return 0;
}

static int try_pull_rtxc_file(struct orx_priv *priv, int fd, cps_progress_fn cb, void *ud)
{
	for (int i = 0; rtxc_paths[i]; i++) {
		uint8_t *data = NULL;
		size_t size = 0;
		if (orx_fmp_read_file(fd, rtxc_paths[i], &data, &size, cb, ud) != 0)
			continue;
		if (size >= ORX_HDR_SIZE && orx_u64_le(data) == ORX_MAGIC) {
			int rc = orx_image_adopt(&priv->cps, data, size);
			if (rc != 0)
				free(data);
			return rc;
		}
		free(data);
	}
	return -1;
}

static int be_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct orx_priv *priv = priv_of(s);
	struct orx_meminfo mems[ORX_MAX_MEMS];
	size_t nmem = 0;
	char info[32];

	if (!priv || s->fd < 0)
		return -1;

	if (orx_cat_info(s->fd, info, sizeof(info)) == 0 && info[0]) {
		snprintf(priv->backup.radio_id, sizeof(priv->backup.radio_id), "%s", info);
		snprintf(priv->cps.radio_id, sizeof(priv->cps.radio_id), "%s", info);
	}

	if (orx_fmp_meminfo(s->fd, mems, ORX_MAX_MEMS, &nmem) != 0)
		return -1;
	if (ensure_ftm(priv, s->fd) != 0)
		return -1;

	orx_backup_clear(&priv->backup);
	snprintf(priv->backup.radio_id, sizeof(priv->backup.radio_id), "%s",
		 priv->cps.radio_id);

	if (nmem > 0) {
		for (size_t i = 0; i < nmem; i++) {
			uint8_t *data = NULL;
			size_t size = 0;
			char msg[64];
			snprintf(msg, sizeof(msg), "OpenRTX mem %zu/%zu", i + 1, nmem);
			if (cb)
				cb(0, 1, msg, ud);
			if (orx_fmp_dump(s->fd, (unsigned)i, mems[i].size, &data, &size, cb,
					 ud) != 0) {
				orx_backup_clear(&priv->backup);
				return -1;
			}
			if (orx_backup_set_mem(&priv->backup, i, &mems[i], data, size) != 0) {
				free(data);
				orx_backup_clear(&priv->backup);
				return -1;
			}
			free(data);
		}
		sync_cps_from_backup(priv);
	}

	/* Prefer a filesystem .rtxc when present (overrides embedded NVM copy). */
	(void)try_pull_rtxc_file(priv, s->fd, cb, ud);

	if (!priv->backup.have && !priv->cps.have)
		return -1;
	return 0;
}

static int be_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct orx_priv *priv = priv_of(s);
	struct orx_meminfo mems[ORX_MAX_MEMS];
	size_t nmem = 0;
	int wrote = 0;

	if (!priv || s->fd < 0)
		return -1;

	if (orx_fmp_meminfo(s->fd, mems, ORX_MAX_MEMS, &nmem) != 0)
		return -1;
	if (ensure_ftm(priv, s->fd) != 0)
		return -1;

	if (priv->backup.have) {
		if (priv->backup.nmem != nmem)
			return -1;
		for (size_t i = 0; i < priv->backup.nmem; i++) {
			if (priv->backup.mems[i].size != mems[i].size)
				return -1;
			if (orx_fmp_flash(s->fd, (unsigned)i, priv->backup.mems[i].data,
					  priv->backup.mems[i].size, cb, ud) != 0)
				return -1;
			wrote = 1;
		}
	} else if (priv->cps.have && nmem >= 1 && priv->cps.size == mems[0].size) {
		if (orx_fmp_flash(s->fd, 0, priv->cps.data, priv->cps.size, cb, ud) != 0)
			return -1;
		wrote = 1;
	}

	/* Also push OBCF to a filesystem path when possible. */
	if (priv->cps.have && orx_image_valid(&priv->cps)) {
		for (int i = 0; rtxc_paths[i]; i++) {
			if (orx_fmp_write_file(s->fd, rtxc_paths[i], priv->cps.data,
					       priv->cps.size, cb, ud) == 0) {
				wrote = 1;
				break;
			}
		}
	}

	return wrote ? 0 : -1;
}

static int be_import_file(struct cps_session *s, const char *path)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || !path)
		return -1;
	if (path_is_orxcp(path)) {
		if (orx_backup_load_file(&priv->backup, path) != 0)
			return -1;
		sync_cps_from_backup(priv);
		return 0;
	}
	if (orx_image_load_file(&priv->cps, path) == 0)
		return 0;
	if (path_is_rtxc(path))
		return orx_image_make_empty(&priv->cps);
	return -1;
}

static int be_export_file(struct cps_session *s, const char *path)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || !path)
		return -1;
	if (path_is_orxcp(path)) {
		if (!priv->backup.have)
			return -1;
		return orx_backup_save_file(&priv->backup, path);
	}
	if (!priv->cps.have) {
		if (path_is_rtxc(path) && orx_image_make_empty(&priv->cps) != 0)
			return -1;
		if (!priv->cps.have)
			return -1;
	}
	return orx_image_save_file(&priv->cps, path);
}

static int be_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct orx_priv *priv = priv_of(s);

	if (!priv || (!priv->cps.have && !priv->backup.have)) {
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
	if (!priv || !orx_image_valid(&priv->cps))
		return 0;
	return orx_list_channels(&priv->cps, out, cap);
}

static int be_get_channel(struct cps_session *s, int number, struct cps_channel *out)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_get_channel(&priv->cps, number, out);
}

static int be_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_channel(&priv->cps, in);
}

static int be_list_contacts(struct cps_session *s, struct cps_contact *out, size_t cap)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv || !orx_image_valid(&priv->cps))
		return 0;
	return orx_list_contacts(&priv->cps, out, cap);
}

static int be_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_contact(&priv->cps, in);
}

static int be_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv || !orx_image_valid(&priv->cps))
		return 0;
	return orx_list_zones(&priv->cps, out, cap);
}

static int be_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_get_zone(&priv->cps, number, out);
}

static int be_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_zone(&priv->cps, in);
}

static int be_get_settings(struct cps_session *s, struct cps_settings *out)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_get_settings(&priv->cps, out);
}

static int be_put_settings(struct cps_session *s, const struct cps_settings *in)
{
	struct orx_priv *priv = priv_of(s);
	if (!priv)
		return -1;
	return orx_put_settings(&priv->cps, in);
}

const struct cps_backend cps_backend_openrtx = {
	.id = "openrtx",
	.display_name = "OpenRTX (rtxlink / .rtxc)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR | CPS_CAP_CONTACTS |
			CPS_CAP_ZONES | CPS_CAP_SETTINGS,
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
	.get_settings = be_get_settings,
	.put_settings = be_put_settings,
};
