#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "callsigndb.h"
#include "cps_serial.h"
#include "codeplug.h"
#include "cps_fast.h"
#include "cps_userdb.h"
#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/*
 * RadioFoundry speaks the open-firmware CPS protocol (same wire + image as
 * OpenUV380 / qdmr UV380). Reuse the OpenGD77 UV380 stack; distinguish by USB
 * product string "RadioFoundry".
 */

const struct cps_backend cps_backend_radiofoundry;

struct rf_priv {
	struct ogd_dev dev;
	struct ogd_image image;
	char path[256];
};

static struct rf_priv *rf_priv(struct cps_session *s)
{
	return s ? (struct rf_priv *)s->priv : NULL;
}

static int path_is_rfcp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return (n >= 5 && strcasecmp(path + n - 5, ".rfcp") == 0) ||
	       (n >= 6 && strcasecmp(path + n - 6, ".ogdcp") == 0);
}

static int ensure_info(struct rf_priv *priv)
{
	if (!priv || priv->dev.fd < 0)
		return -1;
	if (priv->dev.have_info)
		return 0;
	return ogd_read_fw_info(&priv->dev);
}

static int rf_probe(char *dev_out, size_t dev_out_sz)
{
	return ogd_probe_ex(dev_out, dev_out_sz, 1);
}

static int rf_open(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct rf_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	ogd_image_init(&priv->image);
	priv->dev.fd = -1;
	priv->dev.flash_sector = -1;
	s->backend = &cps_backend_radiofoundry;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		if (ogd_open(&priv->dev, device) != 0) {
			free(priv);
			free(s);
			return -1;
		}
		snprintf(priv->path, sizeof(priv->path), "%s", device);
		s->fd = priv->dev.fd;
		if (ogd_read_fw_info(&priv->dev) != 0) {
			ogd_close(&priv->dev);
			free(priv);
			free(s);
			return -1;
		}
		/* RadioFoundry UV380-family boards report openfw type 5–10. */
		ogd_model_set_from_type(&priv->image, priv->dev.info.radio_type);
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "RadioFoundry %s",
			 ogd_radio_type_name(priv->dev.info.radio_type));
	} else {
		priv->image.layout = OGD_LAYOUT_UV380;
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "RadioFoundry");
	}

	*out = s;
	return 0;
}

static void rf_close(struct cps_session *s)
{
	struct rf_priv *priv = rf_priv(s);
	if (!s)
		return;
	if (priv) {
		ogd_close(&priv->dev);
		ogd_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int rf_connect(struct cps_session *s, const char *device)
{
	struct rf_priv *priv = rf_priv(s);

	if (!priv || !device)
		return -1;
	ogd_close(&priv->dev);
	if (ogd_open(&priv->dev, device) != 0)
		return -1;
	snprintf(priv->path, sizeof(priv->path), "%s", device);
	s->fd = priv->dev.fd;
	if (ogd_read_fw_info(&priv->dev) != 0) {
		ogd_close(&priv->dev);
		s->fd = -1;
		return -1;
	}
	if (!priv->image.have) {
		ogd_model_set_from_type(&priv->image, priv->dev.info.radio_type);
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "RadioFoundry %s",
			 ogd_radio_type_name(priv->dev.info.radio_type));
	}
	return 0;
}

static int rf_identify(struct cps_session *s, struct cps_identity *id)
{
	struct rf_priv *priv = rf_priv(s);
	char product[128];

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "RadioFoundry");
	snprintf(id->backend_id, sizeof(id->backend_id), "radiofoundry");

	if (priv && priv->path[0] &&
	    cps_serial_usb_product(priv->path, product, sizeof(product)) == 0 &&
	    product[0]) {
		/* Prefer "RadioFoundry MD-UV380" → keep a short model label. */
		const char *p = product;
		if (strncasecmp(p, "RadioFoundry ", 13) == 0)
			p += 13;
		snprintf(id->model, sizeof(id->model), "%.31s", p);
	} else if (priv && priv->dev.have_info) {
		snprintf(id->model, sizeof(id->model), "%s",
			 ogd_radio_type_name(priv->dev.info.radio_type));
	} else if (priv && priv->image.have && priv->image.model_name[0]) {
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->image.model_name);
	} else {
		snprintf(id->model, sizeof(id->model), "(offline)");
	}

	if (priv && priv->dev.have_info)
		snprintf(id->firmware, sizeof(id->firmware), "%s",
			 priv->dev.info.fw_revision);
	return 0;
}

static uint64_t total_size(void)
{
	return (uint64_t)OGD_SEG0_SIZE + OGD_SEG1_SIZE + OGD_SEG2_SIZE +
	       OGD_SEG3_SIZE;
}

static enum ogd_bank bank_from_mem(enum ogd_mem mem)
{
	return mem == OGD_MEM_EEPROM ? OGD_EEPROM : OGD_FLASH;
}

static int dump_segments(struct ogd_dev *dev, struct ogd_image *img,
			 cps_progress_fn cb, void *ud)
{
	struct ogd_image tmp;
	uint64_t done = 0;
	uint64_t total = total_size();

	ogd_image_init(&tmp);
	ogd_model_set_from_type(&tmp, dev->info.radio_type);
	snprintf(tmp.model_name, sizeof(tmp.model_name), "RadioFoundry %s",
		 ogd_radio_type_name(dev->info.radio_type));
	if (ogd_image_alloc(&tmp) != 0)
		return -1;

	if (ogd_cps_begin_read(dev) != 0) {
		ogd_image_free(&tmp);
		return -1;
	}

	for (int s = 0; s < 4; s++) {
		enum ogd_bank bank = bank_from_mem(ogd_seg_mem(tmp.layout, s));
		uint32_t addr = ogd_seg_addr(tmp.layout, s);
		uint32_t size = ogd_seg_size(s);
		uint8_t *data = ogd_seg_buf(&tmp, s);

		for (uint32_t off = 0; off < size; off += OGD_BLOCK) {
			if (ogd_read_blocks(dev, bank, addr + off, data + off,
					    OGD_BLOCK) != 0) {
				(void)ogd_cps_end(dev);
				ogd_image_free(&tmp);
				return -1;
			}
			done += OGD_BLOCK;
			if (cb)
				cb((unsigned long)done, (unsigned long)total,
				   "read", ud);
		}
	}

	if (ogd_cps_end(dev) != 0) {
		ogd_image_free(&tmp);
		return -1;
	}
	ogd_image_steal(img, &tmp);
	return 0;
}

static int write_segments(struct ogd_dev *dev, const struct ogd_image *img,
			  cps_progress_fn cb, void *ud)
{
	uint64_t done = 0;
	uint64_t total = total_size();

	if (!img || !img->have)
		return -1;

	if (ogd_cps_begin_write(dev) != 0)
		return -1;

	for (int s = 0; s < 4; s++) {
		enum ogd_bank bank = bank_from_mem(ogd_seg_mem(img->layout, s));
		uint32_t addr = ogd_seg_addr(img->layout, s);
		uint32_t size = ogd_seg_size(s);
		const uint8_t *data = ogd_seg_buf_c(img, s);

		for (uint32_t off = 0; off < size; off += OGD_BLOCK) {
			if (ogd_write_blocks(dev, bank, addr + off, data + off,
					     OGD_BLOCK) != 0) {
				(void)ogd_cps_end(dev);
				return -1;
			}
			done += OGD_BLOCK;
			if (cb)
				cb((unsigned long)done, (unsigned long)total,
				   "write", ud);
		}
	}

	if (ogd_cps_end(dev) != 0)
		return -1;
	/* Save + reboot so RadioFoundry reloads the openfw image. */
	(void)ogd_save_reboot(dev);
	return 0;
}

static int rf_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct rf_priv *priv = rf_priv(s);
	enum ogd_layout layout;
	int fast;

	if (!priv || priv->dev.fd < 0)
		return -1;
	if (ensure_info(priv) != 0)
		return -1;
	if (!ogd_radio_type_supported(priv->dev.info.radio_type)) {
		fprintf(stderr, "radiofoundry: unknown radio type %u\n",
			priv->dev.info.radio_type);
		return -1;
	}
	layout = ogd_layout_from_type(priv->dev.info.radio_type);

	/*
	 * Do not mutate priv->image metadata until a read succeeds — a failed
	 * attempt must not leave old buffers labeled as the connected radio.
	 */
	if (rf_cps_fast_probe(priv->dev.fd, layout) == 0) {
		fast = rf_cps_fast_read(priv->dev.fd, &priv->image,
					priv->dev.info.radio_type, cb, ud);
		if (fast == 0)
			return 0;
		fprintf(stderr,
			"radiofoundry: cps-fast read failed; trying open-firmware CPS\n");
	}
	return dump_segments(&priv->dev, &priv->image, cb, ud);
}

static int rf_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct rf_priv *priv = rf_priv(s);
	enum ogd_layout radio_layout;
	int fast;

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (ensure_info(priv) != 0)
		return -1;
	if (!ogd_radio_type_supported(priv->dev.info.radio_type)) {
		fprintf(stderr, "radiofoundry: unknown radio type %u\n",
			priv->dev.info.radio_type);
		return -1;
	}
	radio_layout = ogd_layout_from_type(priv->dev.info.radio_type);
	if (priv->image.layout != radio_layout) {
		fprintf(stderr,
			"radiofoundry: refusing write — image layout does not match radio\n");
		return -1;
	}

	if (rf_cps_fast_probe(priv->dev.fd, radio_layout) == 0) {
		fast = rf_cps_fast_write(priv->dev.fd, &priv->image, cb, ud);
		if (fast == 0)
			return 0; /* cps-fast reloads the image; no save-reboot */
		fprintf(stderr,
			"radiofoundry: cps-fast write failed; trying open-firmware CPS\n");
		/* Wait out a staged commit before openfw touches the same image. */
		(void)rf_cps_fast_quiesce(priv->dev.fd);
	}
	return write_segments(&priv->dev, &priv->image, cb, ud);
}

static int rf_preserve_contacts_from_radio(struct rf_priv *priv)
{
	uint32_t addr = OGD_ADDR_CONTACTS_UV380;
	size_t nbytes = (size_t)OGD_NUM_CONTACTS * OGD_CONTACT_SIZE;
	uint8_t *buf, *dst;

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if ((addr % OGD_BLOCK) != 0 || (nbytes % OGD_BLOCK) != 0)
		return -1;
	dst = ogd_image_ptr_mut(&priv->image, OGD_MEM_FLASH, addr, (uint32_t)nbytes);
	if (!dst)
		return -1;
	buf = malloc(nbytes);
	if (!buf)
		return -1;
	if (ogd_cps_begin_read(&priv->dev) != 0) {
		free(buf);
		return -1;
	}
	if (ogd_read_blocks(&priv->dev, OGD_FLASH, addr, buf, (int)nbytes) != 0) {
		(void)ogd_cps_end(&priv->dev);
		free(buf);
		return -1;
	}
	if (ogd_cps_end(&priv->dev) != 0) {
		free(buf);
		return -1;
	}
	memcpy(dst, buf, nbytes);
	free(buf);
	return 0;
}

static int rf_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			  void *ud)
{
	struct rf_priv *priv = rf_priv(s);

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "radiofoundry: preserving radio contact DB (--no-contacts)\n");
		if (rf_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "radiofoundry: failed to read contacts from radio\n");
			return -1;
		}
	}
	return rf_write_all(s, cb, ud);
}

static int rf_import_file(struct cps_session *s, const char *path)
{
	struct rf_priv *priv = rf_priv(s);
	if (!priv || !path)
		return -1;
	if (!path_is_rfcp(path)) {
		fprintf(stderr, "radiofoundry: supported import is .rfcp/.ogdcp\n");
		return -1;
	}
	return ogd_image_load(&priv->image, path);
}

static int rf_export_file(struct cps_session *s, const char *path)
{
	struct rf_priv *priv = rf_priv(s);
	if (!priv || !path || !priv->image.have)
		return -1;
	if (!path_is_rfcp(path)) {
		fprintf(stderr, "radiofoundry: supported export is .rfcp/.ogdcp\n");
		return -1;
	}
	return ogd_image_save(&priv->image, path);
}

static int rf_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct rf_priv *priv = rf_priv(s);

	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No codeplug loaded");
		return 0;
	}
	if (priv->dev.have_info) {
		enum ogd_layout radio_layout =
			ogd_layout_from_type(priv->dev.info.radio_type);
		if (priv->image.layout != radio_layout) {
			if (err && err_sz)
				snprintf(err, err_sz,
					 "Image layout does not match connected radio");
			return 0;
		}
	}
	return 1;
}

static int rf_list_channels(struct cps_session *s, struct cps_channel *out,
			    size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_channels(&priv->image, out, cap) : -1;
}

static int rf_get_channel(struct cps_session *s, int number,
			  struct cps_channel *out)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_get_channel(&priv->image, number, out) : -1;
}

static int rf_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_channel(&priv->image, in) : -1;
}

static int rf_list_contacts(struct cps_session *s, struct cps_contact *out,
			    size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int rf_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_contact(&priv->image, in) : -1;
}

static int rf_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_zones(&priv->image, out, cap) : -1;
}

static int rf_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_get_zone(&priv->image, number, out) : -1;
}

static int rf_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_zone(&priv->image, in) : -1;
}

static int rf_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int rf_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_scan_list(&priv->image, in) : -1;
}

static int rf_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int rf_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_rx_group(&priv->image, in) : -1;
}

static int rf_list_radio_ids(struct cps_session *s, struct cps_radio_id *out,
			     size_t cap)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_list_radio_ids(&priv->image, out, cap) : -1;
}

static int rf_put_radio_id(struct cps_session *s, const struct cps_radio_id *in)
{
	struct rf_priv *priv = rf_priv(s);
	return priv ? ogd_cp_put_radio_id(&priv->image, in) : -1;
}

static int rf_write_callsign_db(struct cps_session *s, const char *users_json_path,
				const struct cps_callsign_db_opts *opts,
				cps_progress_fn cb, void *ud)
{
	struct rf_priv *priv = rf_priv(s);
	struct cps_userdb db;
	struct ogd_csdb csdb;
	struct cps_callsign_db_opts o = { 0 };
	enum ogd_layout layout;
	size_t maxn;
	int rc = -1;

	if (!s || !priv || !users_json_path || !users_json_path[0])
		return -1;
	if (opts)
		o = *opts;

	if (priv->dev.fd < 0) {
		char path[256];

		if (priv->path[0])
			snprintf(path, sizeof(path), "%s", priv->path);
		else if (ogd_probe_ex(path, sizeof(path), 1) != 0)
			return -1;
		if (rf_connect(s, path) != 0)
			return -1;
	}
	if (ensure_info(priv) != 0)
		return -1;
	if (!ogd_radio_type_supported(priv->dev.info.radio_type)) {
		fprintf(stderr, "radiofoundry: unknown radio type %u\n",
			priv->dev.info.radio_type);
		return -1;
	}

	layout = ogd_layout_from_type(priv->dev.info.radio_type);
	maxn = ogd_callsigndb_max_entries(layout);

	cps_userdb_init(&db);
	if (cps_userdb_load_json(&db, users_json_path) != 0) {
		fprintf(stderr, "radiofoundry: failed to load user DB '%s'\n",
			users_json_path);
		return -1;
	}
	if (cps_userdb_prepare_write(&db, o.country, o.limit, o.near_id, maxn,
				     "RadioFoundry", NULL) != 0) {
		cps_userdb_free(&db);
		return -1;
	}

	if (cb)
		cb(0, 1, "encode", ud);
	if (ogd_callsigndb_encode(layout, db.users, db.count, &csdb) != 0) {
		fprintf(stderr, "radiofoundry: callsign DB encode failed\n");
		cps_userdb_free(&db);
		return -1;
	}
	cps_userdb_free(&db);

	rc = ogd_callsigndb_write(&priv->dev, &csdb, cb, ud);
	ogd_callsigndb_free(&csdb);
	return rc;
}

const struct cps_backend cps_backend_radiofoundry = {
	.id = "radiofoundry",
	.display_name = "RadioFoundry",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RX_GROUPS | CPS_CAP_RADIO_IDS | CPS_CAP_CALLSIGN_DB,
	.probe = rf_probe,
	.open = rf_open,
	.close = rf_close,
	.connect = rf_connect,
	.identify = rf_identify,
	.read_all = rf_read_all,
	.write_all = rf_write_all,
	.write_parts = rf_write_parts,
	.import_file = rf_import_file,
	.export_file = rf_export_file,
	.write_allowed = rf_write_allowed,
	.list_channels = rf_list_channels,
	.get_channel = rf_get_channel,
	.put_channel = rf_put_channel,
	.list_contacts = rf_list_contacts,
	.put_contact = rf_put_contact,
	.list_zones = rf_list_zones,
	.get_zone = rf_get_zone,
	.put_zone = rf_put_zone,
	.list_scan_lists = rf_list_scan_lists,
	.put_scan_list = rf_put_scan_list,
	.list_rx_groups = rf_list_rx_groups,
	.put_rx_group = rf_put_rx_group,
	.list_radio_ids = rf_list_radio_ids,
	.put_radio_id = rf_put_radio_id,
	.write_callsign_db = rf_write_callsign_db,
};
