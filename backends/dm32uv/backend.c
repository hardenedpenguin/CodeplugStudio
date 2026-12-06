#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "callsigndb.h"
#include "codeplug.h"
#include "cps_userdb.h"
#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_dm32uv;

struct dm_priv {
	struct dm_dev dev;
	struct dm_image image;
	char path[256];
};

static struct dm_priv *dm_priv(struct cps_session *s)
{
	return s ? (struct dm_priv *)s->priv : NULL;
}

static int path_is_d32cp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 6 && strcasecmp(path + n - 6, ".d32cp") == 0;
}

static int dm_probe_wrap(char *dev_out, size_t dev_out_sz)
{
	return dm_probe(dev_out, dev_out_sz);
}

static int dm_open_wrap(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct dm_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	dm_image_init(&priv->image);
	priv->dev.fd = -1;
	s->backend = &cps_backend_dm32uv;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		if (dm_open(&priv->dev, device) != 0) {
			free(priv);
			free(s);
			return -1;
		}
		snprintf(priv->path, sizeof(priv->path), "%s", device);
		s->fd = priv->dev.fd;
		if (dm_identify(&priv->dev) != 0) {
			dm_close(&priv->dev);
			free(priv);
			free(s);
			return -1;
		}
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "DM-32UV");
		snprintf(priv->image.fw_version, sizeof(priv->image.fw_version),
			 "%s", priv->dev.fw_version);
		priv->image.cp_lo = priv->dev.cp_lo;
		priv->image.cp_hi = priv->dev.cp_hi;
	}

	*out = s;
	return 0;
}

static void dm_close_wrap(struct cps_session *s)
{
	struct dm_priv *priv = dm_priv(s);
	if (!s)
		return;
	if (priv) {
		dm_close(&priv->dev);
		dm_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int dm_connect(struct cps_session *s, const char *device)
{
	struct dm_priv *priv = dm_priv(s);

	if (!priv || !device)
		return -1;
	dm_close(&priv->dev);
	if (dm_open(&priv->dev, device) != 0)
		return -1;
	snprintf(priv->path, sizeof(priv->path), "%s", device);
	s->fd = priv->dev.fd;
	if (dm_identify(&priv->dev) != 0) {
		dm_close(&priv->dev);
		s->fd = -1;
		return -1;
	}
	if (!priv->image.have) {
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "DM-32UV");
		snprintf(priv->image.fw_version, sizeof(priv->image.fw_version),
			 "%s", priv->dev.fw_version);
		priv->image.cp_lo = priv->dev.cp_lo;
		priv->image.cp_hi = priv->dev.cp_hi;
	}
	return 0;
}

static int dm_identify_wrap(struct cps_session *s, struct cps_identity *id)
{
	struct dm_priv *priv = dm_priv(s);

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Baofeng");
	snprintf(id->backend_id, sizeof(id->backend_id), "dm32uv");

	if (priv && priv->dev.model_id[0]) {
		snprintf(id->model, sizeof(id->model), "DM-32UV (%s)",
			 priv->dev.model_id);
		snprintf(id->firmware, sizeof(id->firmware), "%s",
			 priv->dev.fw_version);
	} else if (priv && priv->image.have) {
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->image.model_name);
		snprintf(id->firmware, sizeof(id->firmware), "%s",
			 priv->image.fw_version);
	} else {
		snprintf(id->model, sizeof(id->model), "(offline)");
	}
	return 0;
}

struct prog_ud {
	cps_progress_fn cb;
	void *ud;
	unsigned long base;
	unsigned long total;
	const char *phase;
};

static void map_progress(unsigned pct, void *ud)
{
	struct prog_ud *p = ud;
	unsigned long done = p->base + (p->total / 4) * pct / 100;
	if (p->cb)
		p->cb(done, p->total, p->phase, p->ud);
}

static int dump_codeplug(struct dm_dev *dev, struct dm_image *img,
			 cps_progress_fn cb, void *ud)
{
	struct dm_addr_map map;
	struct dm_image tmp;
	struct prog_ud pud;
	unsigned long total_blocks = 0;
	unsigned long done = 0;

	dm_image_init(&tmp);
	snprintf(tmp.model_name, sizeof(tmp.model_name), "DM-32UV");
	snprintf(tmp.fw_version, sizeof(tmp.fw_version), "%s", dev->fw_version);
	tmp.cp_lo = dev->cp_lo;
	tmp.cp_hi = dev->cp_hi;

	pud.cb = cb;
	pud.ud = ud;
	pud.base = 0;
	pud.total = 100;
	pud.phase = "map";
	if (dm_build_addr_map(dev, &map, map_progress, &pud) != 0)
		return -1;

	for (int i = 0; i < map.n; i++) {
		if (map.e[i].virt >= DM_VIRT_LO && map.e[i].virt < DM_VIRT_HI)
			total_blocks++;
	}
	if (total_blocks == 0)
		return -1;

	pud.base = pud.total / 4;
	pud.total = pud.base + total_blocks;
	pud.phase = "read";

	for (int i = 0; i < map.n; i++) {
		uint32_t virt = map.e[i].virt;
		uint32_t phys = map.e[i].phys;
		int bi;

		if (virt < DM_VIRT_LO || virt >= DM_VIRT_HI)
			continue;
		if (dm_image_ensure_block(&tmp, virt) != 0) {
			dm_image_free(&tmp);
			return -1;
		}
		bi = -1;
		for (int j = 0; j < tmp.n_blocks; j++) {
			if (tmp.blocks[j].virt == (virt & ~0xfffu)) {
				bi = j;
				break;
			}
		}
		if (bi < 0) {
			dm_image_free(&tmp);
			return -1;
		}
		tmp.blocks[bi].phys = phys;
		if (dm_read(dev, phys, tmp.blocks[bi].data, (int)DM_BLOCK) != 0) {
			dm_image_free(&tmp);
			return -1;
		}
		done++;
		if (cb)
			cb(pud.base + done, pud.base + total_blocks, "read", ud);
	}

	tmp.have = 1;
	dm_image_steal(img, &tmp);
	return 0;
}

static int write_codeplug(struct dm_dev *dev, const struct dm_image *img,
			  cps_progress_fn cb, void *ud)
{
	struct dm_addr_map map;
	struct prog_ud pud;
	unsigned long total = 0, done = 0;

	if (!img || !img->have)
		return -1;

	pud.cb = cb;
	pud.ud = ud;
	pud.base = 0;
	pud.total = 100;
	pud.phase = "map";
	if (dm_build_addr_map(dev, &map, map_progress, &pud) != 0)
		return -1;

	for (int i = 0; i < img->n_blocks; i++) {
		if (img->blocks[i].virt >= DM_VIRT_LO &&
		    img->blocks[i].virt < DM_VIRT_HI &&
		    dm_map_to_phys(&map, img->blocks[i].virt) != UINT32_MAX)
			total++;
	}
	if (total == 0)
		return -1;

	pud.base = pud.total / 4;
	for (int i = 0; i < img->n_blocks; i++) {
		uint32_t virt = img->blocks[i].virt;
		uint32_t phys;

		if (virt < DM_VIRT_LO || virt >= DM_VIRT_HI)
			continue;
		phys = dm_map_to_phys(&map, virt);
		if (phys == UINT32_MAX)
			continue;
		if (dm_write_block(dev, phys, img->blocks[i].data) != 0)
			return -1;
		done++;
		if (cb)
			cb(pud.base + done, pud.base + total, "write", ud);
	}
	return 0;
}

static int dm_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct dm_priv *priv = dm_priv(s);
	if (!priv || priv->dev.fd < 0)
		return -1;
	if (priv->dev.state < 2 && dm_identify(&priv->dev) != 0)
		return -1;
	return dump_codeplug(&priv->dev, &priv->image, cb, ud);
}

static int dm_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct dm_priv *priv = dm_priv(s);
	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (priv->dev.state < 2 && dm_identify(&priv->dev) != 0)
		return -1;
	return write_codeplug(&priv->dev, &priv->image, cb, ud);
}

/* Contact index + 5 data banks (ceil(800/170)). */
#define DM_CONTACT_DATA_BANKS 5

static int dm_preserve_contacts_from_radio(struct dm_priv *priv)
{
	struct dm_addr_map map;
	uint32_t virts[1 + DM_CONTACT_DATA_BANKS];
	int i;

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (priv->dev.state < 2 && dm_identify(&priv->dev) != 0)
		return -1;
	if (dm_build_addr_map(&priv->dev, &map, NULL, NULL) != 0)
		return -1;

	virts[0] = DM_CONTACT_INDEX;
	for (i = 0; i < DM_CONTACT_DATA_BANKS; i++)
		virts[1 + i] = DM_CONTACT_BANKS + (uint32_t)i * DM_BLOCK_SIZE;

	for (i = 0; i < 1 + DM_CONTACT_DATA_BANKS; i++) {
		uint32_t phys = dm_map_to_phys(&map, virts[i]);
		uint8_t *dst = dm_image_ptr_mut(&priv->image, virts[i], DM_BLOCK_SIZE);

		if (phys == UINT32_MAX || !dst)
			return -1;
		if (dm_read(&priv->dev, phys, dst, (int)DM_BLOCK_SIZE) != 0)
			return -1;
	}
	return 0;
}

static int dm_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			  void *ud)
{
	struct dm_priv *priv = dm_priv(s);

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "dm32uv: preserving radio contact DB (--no-contacts)\n");
		if (dm_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "dm32uv: failed to read contacts from radio\n");
			return -1;
		}
	}
	return dm_write_all(s, cb, ud);
}

static int dm_import_file(struct cps_session *s, const char *path)
{
	struct dm_priv *priv = dm_priv(s);
	if (!priv || !path)
		return -1;
	if (!path_is_d32cp(path)) {
		fprintf(stderr, "dm32uv: supported import is .d32cp\n");
		return -1;
	}
	return dm_image_load(&priv->image, path);
}

static int dm_export_file(struct cps_session *s, const char *path)
{
	struct dm_priv *priv = dm_priv(s);
	if (!priv || !path || !priv->image.have)
		return -1;
	if (!path_is_d32cp(path)) {
		fprintf(stderr, "dm32uv: supported export is .d32cp\n");
		return -1;
	}
	return dm_image_save(&priv->image, path);
}

static int dm_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct dm_priv *priv = dm_priv(s);
	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No codeplug loaded");
		return 0;
	}
	return 1;
}

static int dm_list_channels(struct cps_session *s, struct cps_channel *out,
			    size_t cap)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_list_channels(&priv->image, out, cap) : -1;
}

static int dm_get_channel(struct cps_session *s, int number,
			  struct cps_channel *out)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_get_channel(&priv->image, number, out) : -1;
}

static int dm_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_put_channel(&priv->image, in) : -1;
}

static int dm_list_contacts(struct cps_session *s, struct cps_contact *out,
			    size_t cap)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int dm_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_put_contact(&priv->image, in) : -1;
}

static int dm_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_list_zones(&priv->image, out, cap) : -1;
}

static int dm_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_get_zone(&priv->image, number, out) : -1;
}

static int dm_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_put_zone(&priv->image, in) : -1;
}

static int dm_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int dm_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_put_scan_list(&priv->image, in) : -1;
}

static int dm_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int dm_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct dm_priv *priv = dm_priv(s);
	return priv ? dm_cp_put_rx_group(&priv->image, in) : -1;
}

static int dm_write_callsign_db(struct cps_session *s, const char *users_json_path,
				const struct cps_callsign_db_opts *opts,
				cps_progress_fn cb, void *ud)
{
	struct dm_priv *priv = dm_priv(s);
	struct cps_userdb db;
	struct dm_csdb csdb;
	struct cps_callsign_db_opts o = { 0 };
	size_t maxn;
	int i;

	if (!s || !priv || !users_json_path || !users_json_path[0])
		return -1;
	if (opts)
		o = *opts;

	if (priv->dev.fd < 0) {
		char path[256];

		if (priv->path[0])
			snprintf(path, sizeof(path), "%s", priv->path);
		else if (dm_probe(path, sizeof(path)) != 0)
			return -1;
		if (dm_connect(s, path) != 0)
			return -1;
	}
	if (priv->dev.state < 2 && dm_identify(&priv->dev) != 0)
		return -1;

	maxn = dm_callsigndb_max_entries();
	cps_userdb_init(&db);
	if (cps_userdb_load_json(&db, users_json_path) != 0) {
		fprintf(stderr, "dm32uv: failed to load user DB '%s'\n",
			users_json_path);
		return -1;
	}
	if (cps_userdb_prepare_write(&db, o.country, o.limit, o.near_id, maxn,
				     "DM-32UV", NULL) != 0) {
		cps_userdb_free(&db);
		return -1;
	}

	if (cb)
		cb(0, 1, "encode", ud);
	if (dm_callsigndb_encode(&csdb, db.users, db.count) != 0) {
		fprintf(stderr, "dm32uv: callsign DB encode failed\n");
		cps_userdb_free(&db);
		return -1;
	}
	cps_userdb_free(&db);

	if (dm_enter_program(&priv->dev) != 0) {
		fprintf(stderr, "dm32uv: enter program mode failed\n");
		dm_callsigndb_free(&csdb);
		return -1;
	}

	for (i = 0; i < csdb.n_blocks; i++) {
		uint32_t addr = csdb.base + (uint32_t)i * DM_BLOCK;

		if (dm_write_block(&priv->dev, addr,
				   csdb.data + (size_t)i * DM_BLOCK) != 0) {
			fprintf(stderr, "dm32uv: callsign write failed @ 0x%06x\n",
				addr);
			dm_callsigndb_free(&csdb);
			return -1;
		}
		if (cb)
			cb((unsigned long)(i + 1), (unsigned long)csdb.n_blocks,
			   "write", ud);
	}
	dm_callsigndb_free(&csdb);
	return 0;
}

const struct cps_backend cps_backend_dm32uv = {
	.id = "dm32uv",
	.display_name = "Baofeng DM-32UV",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RX_GROUPS | CPS_CAP_CALLSIGN_DB,
	.probe = dm_probe_wrap,
	.open = dm_open_wrap,
	.close = dm_close_wrap,
	.connect = dm_connect,
	.identify = dm_identify_wrap,
	.read_all = dm_read_all,
	.write_all = dm_write_all,
	.write_parts = dm_write_parts,
	.import_file = dm_import_file,
	.export_file = dm_export_file,
	.write_allowed = dm_write_allowed,
	.list_channels = dm_list_channels,
	.get_channel = dm_get_channel,
	.put_channel = dm_put_channel,
	.list_contacts = dm_list_contacts,
	.put_contact = dm_put_contact,
	.list_zones = dm_list_zones,
	.get_zone = dm_get_zone,
	.put_zone = dm_put_zone,
	.list_scan_lists = dm_list_scan_lists,
	.put_scan_list = dm_put_scan_list,
	.list_rx_groups = dm_list_rx_groups,
	.put_rx_group = dm_put_rx_group,
	.write_callsign_db = dm_write_callsign_db,
};
