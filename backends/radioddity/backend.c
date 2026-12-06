#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "callsigndb.h"
#include "codeplug.h"
#include "cps_userdb.h"
#include "hid.h"
#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_radioddity;

struct rd_priv {
	struct rd_dev dev;
	struct rd_image image;
};

static struct rd_priv *rd_priv(struct cps_session *s)
{
	return s ? (struct rd_priv *)s->priv : NULL;
}

static int path_is_rdcp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 5 && strcasecmp(path + n - 5, ".rdcp") == 0;
}

static void model_name_from_id(const char *id, char *out, size_t out_sz)
{
	enum rd_model m = rd_model_from_id(id);
	snprintf(out, out_sz, "%s", m == RD_MODEL_RD5R ? "RD-5R" : "GD-77");
}

static int rd_probe(char *dev_out, size_t dev_out_sz)
{
	if (rd_hid_probe() != 0)
		return -1;
	if (dev_out && dev_out_sz)
		snprintf(dev_out, dev_out_sz, "hid:%04x:%04x", RD_HID_VID,
			 RD_HID_PID);
	return 0;
}

static int rd_open(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct rd_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	rd_image_init(&priv->image);
	priv->dev.current_bank = RD_BANK_NONE;
	s->backend = &cps_backend_radioddity;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		priv->dev.hid = rd_hid_open();
		if (!priv->dev.hid) {
			free(priv);
			free(s);
			return -1;
		}
		if (rd_enter_program(&priv->dev) != 0) {
			rd_hid_close(priv->dev.hid);
			free(priv);
			free(s);
			return -1;
		}
		/* Empty session: seed image model from the live radio. */
		rd_model_set_name(&priv->image,
				  rd_model_from_id(priv->dev.model_id));
	}

	*out = s;
	return 0;
}

static void rd_close(struct cps_session *s)
{
	struct rd_priv *priv = rd_priv(s);
	if (!s)
		return;
	if (priv) {
		if (priv->dev.hid) {
			(void)rd_leave_program(&priv->dev, 0);
			rd_hid_close(priv->dev.hid);
			priv->dev.hid = NULL;
		}
		rd_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int rd_connect(struct cps_session *s, const char *device)
{
	struct rd_priv *priv = rd_priv(s);
	(void)device;
	if (!priv)
		return -1;
	if (priv->dev.hid) {
		(void)rd_leave_program(&priv->dev, 0);
		rd_hid_close(priv->dev.hid);
		priv->dev.hid = NULL;
	}
	priv->dev.hid = rd_hid_open();
	if (!priv->dev.hid)
		return -1;
	priv->dev.in_program = 0;
	priv->dev.current_bank = RD_BANK_NONE;
	if (rd_enter_program(&priv->dev) != 0) {
		rd_hid_close(priv->dev.hid);
		priv->dev.hid = NULL;
		return -1;
	}
	/*
	 * Keep a loaded backup's model. If there is no image yet (offline
	 * open then connect), seed from the live radio so the first
	 * channel edit matches write_all's model guard.
	 */
	if (!priv->image.have)
		rd_model_set_name(&priv->image,
				  rd_model_from_id(priv->dev.model_id));
	return 0;
}

static int rd_identify(struct cps_session *s, struct cps_identity *id)
{
	struct rd_priv *priv = rd_priv(s);

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Radioddity");
	snprintf(id->backend_id, sizeof(id->backend_id), "radioddity");

	/* Prefer live radio model; fall back to loaded image. */
	if (priv && priv->dev.model_id[0])
		model_name_from_id(priv->dev.model_id, id->model, sizeof(id->model));
	else if (priv && priv->image.have && priv->image.model_name[0])
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->image.model_name);
	else
		snprintf(id->model, sizeof(id->model), "(offline)");

	if (priv && priv->dev.model_id[0])
		snprintf(id->firmware, sizeof(id->firmware), "%s",
			 priv->dev.model_id);
	return 0;
}

static int dump_segments(struct rd_dev *dev, struct rd_image *img,
			 cps_progress_fn cb, void *ud)
{
	struct rd_image tmp;
	uint64_t total = RD_SEG0_SIZE + RD_SEG1_SIZE;
	uint64_t done = 0;

	rd_image_init(&tmp);
	if (rd_image_alloc(&tmp) != 0)
		return -1;
	rd_model_set_name(&tmp, rd_model_from_id(dev->model_id));

	for (uint32_t off = 0; off < RD_SEG0_SIZE; off += 32) {
		if (rd_read_blocks(dev, RD_SEG0_ADDR + off, tmp.seg0 + off, 32) !=
		    0) {
			rd_image_free(&tmp);
			return -1;
		}
		done += 32;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "read", ud);
	}
	for (uint32_t off = 0; off < RD_SEG1_SIZE; off += 32) {
		if (rd_read_blocks(dev, RD_SEG1_ADDR + off, tmp.seg1 + off, 32) !=
		    0) {
			rd_image_free(&tmp);
			return -1;
		}
		done += 32;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "read", ud);
	}

	rd_image_steal(img, &tmp);
	return 0;
}

static int write_segments(struct rd_dev *dev, const struct rd_image *img,
			  cps_progress_fn cb, void *ud)
{
	uint64_t total = RD_SEG0_SIZE + RD_SEG1_SIZE;
	uint64_t done = 0;

	if (!img || !img->have)
		return -1;
	for (uint32_t off = 0; off < RD_SEG0_SIZE; off += 32) {
		if (rd_write_blocks(dev, RD_SEG0_ADDR + off, img->seg0 + off,
				    32) != 0)
			return -1;
		done += 32;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "write",
			   ud);
	}
	for (uint32_t off = 0; off < RD_SEG1_SIZE; off += 32) {
		if (rd_write_blocks(dev, RD_SEG1_ADDR + off, img->seg1 + off,
				    32) != 0)
			return -1;
		done += 32;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "write",
			   ud);
	}
	return 0;
}

static int rd_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct rd_priv *priv = rd_priv(s);
	int rc;

	if (!priv || !priv->dev.hid)
		return -1;
	if (!priv->dev.in_program && rd_enter_program(&priv->dev) != 0)
		return -1;
	rc = dump_segments(&priv->dev, &priv->image, cb, ud);
	(void)rd_leave_program(&priv->dev, 0);
	return rc;
}

static int rd_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct rd_priv *priv = rd_priv(s);
	int rc;
	enum rd_model radio_model;

	if (!priv || !priv->dev.hid || !priv->image.have)
		return -1;

	radio_model = rd_model_from_id(priv->dev.model_id);
	if (priv->image.model != radio_model) {
		fprintf(stderr,
			"radioddity: refusing write — image is %s but radio is %s\n",
			priv->image.model_name,
			radio_model == RD_MODEL_RD5R ? "RD-5R" : "GD-77");
		return -1;
	}

	if (!priv->dev.in_program && rd_enter_program(&priv->dev) != 0)
		return -1;
	rc = write_segments(&priv->dev, &priv->image, cb, ud);
	if (rc != 0) {
		(void)rd_leave_program(&priv->dev, 1);
		return rc;
	}
	/* ENDW finalizes the restore; propagate failure. */
	if (rd_leave_program(&priv->dev, 1) != 0)
		return -1;
	return 0;
}

static int rd_preserve_contacts_from_radio(struct rd_priv *priv)
{
	uint32_t addr, nbytes, read_addr, read_len, skip, off;
	uint8_t *dst, *buf;
	int nct;

	if (!priv || !priv->dev.hid || !priv->image.have)
		return -1;
	nct = priv->image.model == RD_MODEL_RD5R ? RD_NUM_CONTACTS_RD5R
						 : RD_NUM_CONTACTS_GD77;
	addr = priv->image.model == RD_MODEL_RD5R ? RD_ADDR_CONTACTS_RD5R
						  : RD_ADDR_CONTACTS_GD77;
	nbytes = (uint32_t)nct * RD_CONTACT_SIZE;
	dst = rd_image_ptr_mut(&priv->image, addr, nbytes);
	if (!dst)
		return -1;
	read_addr = addr & ~31u;
	skip = addr - read_addr;
	read_len = (skip + nbytes + 31u) & ~31u;
	buf = malloc(read_len);
	if (!buf)
		return -1;
	if (!priv->dev.in_program && rd_enter_program(&priv->dev) != 0) {
		free(buf);
		return -1;
	}
	for (off = 0; off < read_len; off += 32) {
		if (rd_read_blocks(&priv->dev, read_addr + off, buf + off, 32) != 0) {
			free(buf);
			return -1;
		}
	}
	memcpy(dst, buf + skip, nbytes);
	free(buf);
	return 0;
}

static int rd_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			  void *ud)
{
	struct rd_priv *priv = rd_priv(s);

	if (!priv || !priv->dev.hid || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "radioddity: preserving radio contact DB (--no-contacts)\n");
		if (rd_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "radioddity: failed to read contacts from radio\n");
			return -1;
		}
	}
	return rd_write_all(s, cb, ud);
}

static int rd_import_file(struct cps_session *s, const char *path)
{
	struct rd_priv *priv = rd_priv(s);
	if (!priv || !path)
		return -1;
	if (!path_is_rdcp(path)) {
		fprintf(stderr, "radioddity: supported import is .rdcp\n");
		return -1;
	}
	return rd_image_load(&priv->image, path);
}

static int rd_export_file(struct cps_session *s, const char *path)
{
	struct rd_priv *priv = rd_priv(s);
	if (!priv || !path || !priv->image.have)
		return -1;
	if (!path_is_rdcp(path)) {
		fprintf(stderr, "radioddity: supported export is .rdcp\n");
		return -1;
	}
	return rd_image_save(&priv->image, path);
}

static int rd_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct rd_priv *priv = rd_priv(s);
	enum rd_model radio_model;

	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No codeplug loaded");
		return 0;
	}
	if (!priv->dev.model_id[0])
		return 1; /* offline / unknown — let write_all open first */
	radio_model = rd_model_from_id(priv->dev.model_id);
	if (priv->image.model != radio_model) {
		if (err && err_sz)
			snprintf(err, err_sz,
				 "Image is %s but connected radio is %s",
				 priv->image.model_name,
				 radio_model == RD_MODEL_RD5R ? "RD-5R" : "GD-77");
		return 0;
	}
	return 1;
}

static int rd_list_channels(struct cps_session *s, struct cps_channel *out,
			    size_t cap)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_list_channels(&priv->image, out, cap) : -1;
}

static int rd_get_channel(struct cps_session *s, int number,
			  struct cps_channel *out)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_get_channel(&priv->image, number, out) : -1;
}

static int rd_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_put_channel(&priv->image, in) : -1;
}

static int rd_list_contacts(struct cps_session *s, struct cps_contact *out,
			    size_t cap)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int rd_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_put_contact(&priv->image, in) : -1;
}

static int rd_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_list_zones(&priv->image, out, cap) : -1;
}

static int rd_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_get_zone(&priv->image, number, out) : -1;
}

static int rd_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_put_zone(&priv->image, in) : -1;
}

static int rd_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int rd_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_put_scan_list(&priv->image, in) : -1;
}

static int rd_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int rd_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct rd_priv *priv = rd_priv(s);
	return priv ? rd_cp_put_rx_group(&priv->image, in) : -1;
}

static int rd_write_callsign_db(struct cps_session *s, const char *users_json_path,
				const struct cps_callsign_db_opts *opts,
				cps_progress_fn cb, void *ud)
{
	struct rd_priv *priv = rd_priv(s);
	struct cps_userdb db;
	struct rd_csdb csdb;
	struct cps_callsign_db_opts o = { 0 };
	size_t maxn, off, chunk;
	int rc = -1;

	if (!s || !priv || !users_json_path || !users_json_path[0])
		return -1;
	if (opts)
		o = *opts;

	if (!priv->dev.hid) {
		if (rd_connect(s, NULL) != 0)
			return -1;
	}
	if (!priv->dev.in_program && rd_enter_program(&priv->dev) != 0)
		return -1;

	maxn = rd_callsigndb_max_entries();
	cps_userdb_init(&db);
	if (cps_userdb_load_json(&db, users_json_path) != 0) {
		fprintf(stderr, "radioddity: failed to load user DB '%s'\n",
			users_json_path);
		return -1;
	}
	if (cps_userdb_prepare_write(&db, o.country, o.limit, o.near_id, maxn,
				     "GD-77", NULL) != 0) {
		cps_userdb_free(&db);
		return -1;
	}

	if (cb)
		cb(0, 1, "encode", ud);
	if (rd_callsigndb_encode(&csdb, db.users, db.count) != 0) {
		fprintf(stderr, "radioddity: callsign DB encode failed\n");
		cps_userdb_free(&db);
		return -1;
	}
	cps_userdb_free(&db);

	/* Bank 3: 0x0000–0xFFFF; bank 4: remainder at 0x0000 within bank. */
	for (off = 0; off < csdb.size; ) {
		enum rd_bank bank =
			(off < 0x10000u) ? RD_BANK_CS_LOWER : RD_BANK_CS_UPPER;
		uint32_t addr = (uint32_t)(off & 0xffffu);
		size_t remaining = csdb.size - off;
		size_t bank_left = 0x10000u - (size_t)addr;

		chunk = remaining < bank_left ? remaining : bank_left;
		if (rd_write_bank(&priv->dev, bank, addr, csdb.data + off,
				  (int)chunk) != 0) {
			fprintf(stderr,
				"radioddity: callsign write failed bank %d @ 0x%04x\n",
				(int)bank, addr);
			goto out;
		}
		off += chunk;
		if (cb)
			cb((unsigned long)off, (unsigned long)csdb.size, "write",
			   ud);
	}
	(void)rd_leave_program(&priv->dev, 1);
	rc = 0;
out:
	rd_callsigndb_free(&csdb);
	return rc;
}

const struct cps_backend cps_backend_radioddity = {
	.id = "radioddity",
	.display_name = "Radioddity GD-77 / RD-5R",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RX_GROUPS | CPS_CAP_CALLSIGN_DB,
	.probe = rd_probe,
	.open = rd_open,
	.close = rd_close,
	.connect = rd_connect,
	.identify = rd_identify,
	.read_all = rd_read_all,
	.write_all = rd_write_all,
	.write_parts = rd_write_parts,
	.import_file = rd_import_file,
	.export_file = rd_export_file,
	.write_allowed = rd_write_allowed,
	.list_channels = rd_list_channels,
	.get_channel = rd_get_channel,
	.put_channel = rd_put_channel,
	.list_contacts = rd_list_contacts,
	.put_contact = rd_put_contact,
	.list_zones = rd_list_zones,
	.get_zone = rd_get_zone,
	.put_zone = rd_put_zone,
	.list_scan_lists = rd_list_scan_lists,
	.put_scan_list = rd_put_scan_list,
	.list_rx_groups = rd_list_rx_groups,
	.put_rx_group = rd_put_rx_group,
	.write_callsign_db = rd_write_callsign_db,
};
