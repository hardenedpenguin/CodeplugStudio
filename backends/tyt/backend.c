#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "callsigndb.h"
#include "codeplug.h"
#include "cps_userdb.h"
#include "dfu.h"
#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_tyt;

struct tyt_priv {
	struct tyt_dfu *dfu;
	struct tyt_image image;
	char radio_id[32];
};

static struct tyt_priv *tyt_priv(struct cps_session *s)
{
	return s ? (struct tyt_priv *)s->priv : NULL;
}

static int path_is_tytcp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 6 && strcasecmp(path + n - 6, ".tytcp") == 0;
}

static int path_is_rdt(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 4 && strcasecmp(path + n - 4, ".rdt") == 0;
}

static int tyt_probe(char *dev_out, size_t dev_out_sz)
{
	if (tyt_dfu_probe() != 0)
		return -1;
	if (dev_out && dev_out_sz)
		snprintf(dev_out, dev_out_sz, "dfu:%04x:%04x", TYT_DFU_VID, TYT_DFU_PID);
	return 0;
}

static int tyt_open(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct tyt_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	tyt_image_init(&priv->image);
	s->backend = &cps_backend_tyt;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		priv->dfu = tyt_dfu_open();
		if (!priv->dfu) {
			free(priv);
			free(s);
			return -1;
		}
		if (tyt_enter_program(priv->dfu) != 0) {
			tyt_dfu_close(priv->dfu);
			free(priv);
			free(s);
			return -1;
		}
		(void)tyt_identify(priv->dfu, priv->radio_id, sizeof(priv->radio_id));
	}

	*out = s;
	return 0;
}

static void tyt_close(struct cps_session *s)
{
	struct tyt_priv *priv = tyt_priv(s);
	if (!s)
		return;
	if (priv) {
		if (priv->dfu) {
			(void)tyt_reboot(priv->dfu);
			tyt_dfu_close(priv->dfu);
		}
		tyt_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int tyt_connect(struct cps_session *s, const char *device)
{
	struct tyt_priv *priv = tyt_priv(s);
	(void)device;
	if (!priv)
		return -1;
	if (priv->dfu) {
		tyt_dfu_close(priv->dfu);
		priv->dfu = NULL;
	}
	priv->dfu = tyt_dfu_open();
	if (!priv->dfu)
		return -1;
	if (tyt_enter_program(priv->dfu) != 0) {
		tyt_dfu_close(priv->dfu);
		priv->dfu = NULL;
		return -1;
	}
	(void)tyt_identify(priv->dfu, priv->radio_id, sizeof(priv->radio_id));
	return 0;
}

static void map_model_name(const char *id, char *model, size_t model_sz)
{
	if (!id || !id[0]) {
		snprintf(model, model_sz, "TYT");
		return;
	}
	/* DFU Identify strings (qdmr TyTInterface); Retevis aliases noted in docs. */
	if (strcmp(id, "DR780") == 0)
		snprintf(model, model_sz, "MD-380"); /* RT8 */
	else if (strcmp(id, "MD390") == 0)
		snprintf(model, model_sz, "MD-390");
	else if (strcmp(id, "MD-UV380") == 0)
		snprintf(model, model_sz, "MD-UV380");
	else if (strcmp(id, "MD-UV390") == 0)
		snprintf(model, model_sz, "MD-UV390"); /* RT3S */
	else if (strcmp(id, "2017") == 0)
		snprintf(model, model_sz, "MD-2017"); /* RT82 */
	else if (strcmp(id, "DM-1701") == 0)
		snprintf(model, model_sz, "DM-1701"); /* RT84 */
	else
		snprintf(model, model_sz, "%s", id);
}

static enum tyt_family family_from_radio_id(const char *id)
{
	if (id && (strcmp(id, "DR780") == 0 || strcmp(id, "MD390") == 0))
		return TYT_FAMILY_MD380;
	return TYT_FAMILY_UV380;
}

static int tyt_identify_session(struct cps_session *s, struct cps_identity *id)
{
	struct tyt_priv *priv = tyt_priv(s);

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "TYT/Retevis");
	snprintf(id->backend_id, sizeof(id->backend_id), "tyt");
	if (priv && priv->radio_id[0])
		map_model_name(priv->radio_id, id->model, sizeof(id->model));
	else if (priv && priv->image.have && priv->image.model[0])
		snprintf(id->model, sizeof(id->model), "%s", priv->image.model);
	else
		snprintf(id->model, sizeof(id->model), "(offline)");
	return 0;
}

static int dump_segments(struct tyt_dfu *dfu, struct tyt_image *img, cps_progress_fn cb,
			 void *ud)
{
	uint64_t total;
	uint64_t done = 0;

	if (tyt_image_alloc(img) != 0)
		return -1;
	total = TYT_SEG0_SIZE;
	if (img->family == TYT_FAMILY_UV380)
		total += TYT_SEG1_SIZE;
	if (tyt_mem_read(dfu, TYT_SEG0_ADDR, img->seg0, TYT_SEG0_SIZE) != 0)
		return -1;
	done = TYT_SEG0_SIZE;
	if (cb)
		cb((unsigned long)done, (unsigned long)total, "memory", ud);
	if (img->family == TYT_FAMILY_UV380) {
		if (tyt_mem_read(dfu, TYT_SEG1_ADDR, img->seg1, TYT_SEG1_SIZE) != 0)
			return -1;
		done = total;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "memory", ud);
	}
	return 0;
}

static int restore_segments(struct tyt_dfu *dfu, struct tyt_image *img, cps_progress_fn cb,
			    void *ud)
{
	uint64_t total;
	uint64_t done = 0;

	if (!img->have)
		return -1;
	total = TYT_SEG0_SIZE;
	if (img->family == TYT_FAMILY_UV380)
		total += TYT_SEG1_SIZE;
	if (tyt_mem_erase(dfu, TYT_SEG0_ADDR, TYT_SEG0_SIZE) != 0)
		return -1;
	if (img->family == TYT_FAMILY_UV380) {
		if (tyt_mem_erase(dfu, TYT_SEG1_ADDR, TYT_SEG1_SIZE) != 0)
			return -1;
	}
	if (tyt_mem_write(dfu, TYT_SEG0_ADDR, img->seg0, TYT_SEG0_SIZE) != 0)
		return -1;
	done = TYT_SEG0_SIZE;
	if (cb)
		cb((unsigned long)done, (unsigned long)total, "memory", ud);
	if (img->family == TYT_FAMILY_UV380) {
		if (tyt_mem_write(dfu, TYT_SEG1_ADDR, img->seg1, TYT_SEG1_SIZE) != 0)
			return -1;
		done = total;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "memory", ud);
	}
	return 0;
}

static int tyt_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct tyt_priv *priv = tyt_priv(s);

	if (!priv || !priv->dfu)
		return -1;
	tyt_image_set_family(&priv->image, family_from_radio_id(priv->radio_id));
	if (dump_segments(priv->dfu, &priv->image, cb, ud) != 0)
		return -1;
	map_model_name(priv->radio_id, priv->image.model, sizeof(priv->image.model));
	return 0;
}

static int tyt_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct tyt_priv *priv = tyt_priv(s);

	if (!priv || !priv->dfu || !priv->image.have)
		return -1;
	tyt_cp_clamp_boot_channels(&priv->image);
	return restore_segments(priv->dfu, &priv->image, cb, ud);
}

static int tyt_preserve_contacts_from_radio(struct tyt_priv *priv)
{
	uint32_t addr, read_addr;
	size_t nbytes, read_len, skip;
	uint8_t *buf, *dst;

	if (!priv || !priv->dfu || !priv->image.have)
		return -1;
	addr = tyt_addr_contacts(&priv->image);
	nbytes = (size_t)tyt_num_contacts(&priv->image) * TYT_CONTACT_SIZE;
	read_addr = addr - (addr % TYT_BLOCK);
	skip = (size_t)(addr - read_addr);
	read_len = (skip + nbytes + TYT_BLOCK - 1u) / TYT_BLOCK * TYT_BLOCK;
	buf = malloc(read_len);
	dst = tyt_image_ptr_mut(&priv->image, addr, (uint32_t)nbytes);
	if (!buf || !dst) {
		free(buf);
		return -1;
	}
	if (tyt_mem_read(priv->dfu, read_addr, buf, read_len) != 0) {
		free(buf);
		return -1;
	}
	memcpy(dst, buf + skip, nbytes);
	free(buf);
	return 0;
}

static int tyt_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			   void *ud)
{
	struct tyt_priv *priv = tyt_priv(s);

	if (!priv || !priv->dfu || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "tyt: preserving radio contact DB (--no-contacts)\n");
		if (tyt_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "tyt: failed to read contacts from radio\n");
			return -1;
		}
	}
	return tyt_write_all(s, cb, ud);
}

static int tyt_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct tyt_priv *priv = tyt_priv(s);

	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "no TYT codeplug image loaded");
		return -1;
	}
	if (!priv->dfu) {
		if (err && err_sz)
			snprintf(err, err_sz, "no TYT DFU device open (put radio in DFU/program mode)");
		return -1;
	}
	return 0;
}

static int tyt_import_file(struct cps_session *s, const char *path)
{
	struct tyt_priv *priv = tyt_priv(s);
	if (!priv || !path)
		return -1;
	if (path_is_tytcp(path))
		return tyt_image_load(&priv->image, path);
	if (path_is_rdt(path))
		return tyt_image_load_rdt(&priv->image, path);
	fprintf(stderr, "tyt: supported imports are .tytcp and .rdt\n");
	return -1;
}

static int tyt_export_file(struct cps_session *s, const char *path)
{
	struct tyt_priv *priv = tyt_priv(s);
	if (!priv || !priv->image.have || !path)
		return -1;
	if (path_is_tytcp(path))
		return tyt_image_save(&priv->image, path);
	if (path_is_rdt(path))
		return tyt_image_save_rdt(&priv->image, path);
	fprintf(stderr, "tyt: supported exports are .tytcp and .rdt\n");
	return -1;
}

static int tyt_list_channels(struct cps_session *s, struct cps_channel *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_channels(&priv->image, out, cap) : -1;
}

static int tyt_get_channel(struct cps_session *s, int number, struct cps_channel *out)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_get_channel(&priv->image, number, out) : -1;
}

static int tyt_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_channel(&priv->image, in) : -1;
}

static int tyt_list_contacts(struct cps_session *s, struct cps_contact *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int tyt_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_contact(&priv->image, in) : -1;
}

static int tyt_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_zones(&priv->image, out, cap) : -1;
}

static int tyt_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_get_zone(&priv->image, number, out) : -1;
}

static int tyt_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_zone(&priv->image, in) : -1;
}

static int tyt_list_scan_lists(struct cps_session *s, struct cps_scan_list *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int tyt_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_scan_list(&priv->image, in) : -1;
}

static int tyt_list_rx_groups(struct cps_session *s, struct cps_rx_group *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int tyt_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_rx_group(&priv->image, in) : -1;
}

static int tyt_list_radio_ids(struct cps_session *s, struct cps_radio_id *out, size_t cap)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_list_radio_ids(&priv->image, out, cap) : -1;
}

static int tyt_put_radio_id(struct cps_session *s, const struct cps_radio_id *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_radio_id(&priv->image, in) : -1;
}

static int tyt_get_settings(struct cps_session *s, struct cps_settings *out)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_get_settings(&priv->image, out) : -1;
}

static int tyt_put_settings(struct cps_session *s, const struct cps_settings *in)
{
	struct tyt_priv *priv = tyt_priv(s);
	return priv ? tyt_cp_put_settings(&priv->image, in) : -1;
}

static int tyt_write_callsign_db(struct cps_session *s, const char *users_json_path,
				 const struct cps_callsign_db_opts *opts,
				 cps_progress_fn cb, void *ud)
{
	struct tyt_priv *priv = tyt_priv(s);
	struct cps_userdb db;
	struct tyt_csdb csdb;
	struct cps_callsign_db_opts o = { 0 };
	size_t maxn;
	char label[48];

	if (!s || !priv || !users_json_path || !users_json_path[0])
		return -1;
	if (opts)
		o = *opts;

	if (!priv->dfu) {
		if (tyt_connect(s, NULL) != 0)
			return -1;
	}
	if (!priv->radio_id[0])
		(void)tyt_identify(priv->dfu, priv->radio_id, sizeof(priv->radio_id));

	maxn = tyt_callsigndb_max_entries(priv->radio_id);
	if (maxn == 0) {
		fprintf(stderr,
			"tyt: callsign DB not supported on MD-380/390 family\n");
		return -1;
	}

	map_model_name(priv->radio_id, label, sizeof(label));
	cps_userdb_init(&db);
	if (cps_userdb_load_json(&db, users_json_path) != 0) {
		fprintf(stderr, "tyt: failed to load user DB '%s'\n",
			users_json_path);
		return -1;
	}
	if (cps_userdb_prepare_write(&db, o.country, o.limit, o.near_id, maxn,
				     label, NULL) != 0) {
		cps_userdb_free(&db);
		return -1;
	}

	if (cb)
		cb(0, 1, "encode", ud);
	if (tyt_callsigndb_encode(&csdb, db.users, db.count) != 0) {
		fprintf(stderr, "tyt: callsign DB encode failed\n");
		cps_userdb_free(&db);
		return -1;
	}
	cps_userdb_free(&db);

	if (cb)
		cb(0, 2, "erase", ud);
	if (tyt_mem_erase(priv->dfu, csdb.addr, csdb.size) != 0) {
		fprintf(stderr, "tyt: callsign DB erase failed\n");
		tyt_callsigndb_free(&csdb);
		return -1;
	}
	if (cb)
		cb(1, 2, "write", ud);
	if (tyt_mem_write(priv->dfu, csdb.addr, csdb.data, csdb.size) != 0) {
		fprintf(stderr, "tyt: callsign DB write failed\n");
		tyt_callsigndb_free(&csdb);
		return -1;
	}
	if (cb)
		cb(2, 2, "done", ud);
	tyt_callsigndb_free(&csdb);
	return 0;
}

const struct cps_backend cps_backend_tyt = {
	.id = "tyt",
	.display_name =
		"TYT / Retevis / Baofeng (MD-UV380/390, MD-380/390, MD-2017, DM-1701)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR | CPS_CAP_CONTACTS |
			CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS | CPS_CAP_RX_GROUPS |
			CPS_CAP_RADIO_IDS | CPS_CAP_SETTINGS | CPS_CAP_CALLSIGN_DB,
	.probe = tyt_probe,
	.open = tyt_open,
	.close = tyt_close,
	.connect = tyt_connect,
	.identify = tyt_identify_session,
	.read_all = tyt_read_all,
	.write_all = tyt_write_all,
	.write_parts = tyt_write_parts,
	.import_file = tyt_import_file,
	.export_file = tyt_export_file,
	.write_allowed = tyt_write_allowed,
	.list_channels = tyt_list_channels,
	.get_channel = tyt_get_channel,
	.put_channel = tyt_put_channel,
	.list_contacts = tyt_list_contacts,
	.put_contact = tyt_put_contact,
	.list_zones = tyt_list_zones,
	.get_zone = tyt_get_zone,
	.put_zone = tyt_put_zone,
	.list_scan_lists = tyt_list_scan_lists,
	.put_scan_list = tyt_put_scan_list,
	.list_rx_groups = tyt_list_rx_groups,
	.put_rx_group = tyt_put_rx_group,
	.list_radio_ids = tyt_list_radio_ids,
	.put_radio_id = tyt_put_radio_id,
	.get_settings = tyt_get_settings,
	.put_settings = tyt_put_settings,
	.write_callsign_db = tyt_write_callsign_db,
};
