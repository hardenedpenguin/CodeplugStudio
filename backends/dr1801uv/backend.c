#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "codeplug.h"
#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_dr1801uv;

struct dr_priv {
	struct dr_dev dev;
	struct dr_image image;
	char path[256];
};

static struct dr_priv *dr_priv(struct cps_session *s)
{
	return s ? (struct dr_priv *)s->priv : NULL;
}

static int path_is_d18cp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 6 && strcasecmp(path + n - 6, ".d18cp") == 0;
}

static int dr_probe_wrap(char *dev_out, size_t dev_out_sz)
{
	return dr_probe(dev_out, dev_out_sz);
}

static int dr_open_wrap(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct dr_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	dr_image_init(&priv->image);
	priv->dev.fd = -1;
	s->backend = &cps_backend_dr1801uv;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		if (dr_open(&priv->dev, device) != 0) {
			free(priv);
			free(s);
			return -1;
		}
		snprintf(priv->path, sizeof(priv->path), "%s", device);
		s->fd = priv->dev.fd;
		if (dr_identify(&priv->dev) != 0) {
			dr_close(&priv->dev);
			free(priv);
			free(s);
			return -1;
		}
		snprintf(priv->image.model_name, sizeof(priv->image.model_name),
			 "DR-1801UV");
	}

	*out = s;
	return 0;
}

static void dr_close_wrap(struct cps_session *s)
{
	struct dr_priv *priv = dr_priv(s);
	if (!s)
		return;
	if (priv) {
		dr_close(&priv->dev);
		dr_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int dr_connect(struct cps_session *s, const char *device)
{
	struct dr_priv *priv = dr_priv(s);

	if (!priv || !device)
		return -1;
	dr_close(&priv->dev);
	if (dr_open(&priv->dev, device) != 0)
		return -1;
	snprintf(priv->path, sizeof(priv->path), "%s", device);
	s->fd = priv->dev.fd;
	if (dr_identify(&priv->dev) != 0) {
		dr_close(&priv->dev);
		s->fd = -1;
		return -1;
	}
	return 0;
}

static int dr_identify_wrap(struct cps_session *s, struct cps_identity *id)
{
	struct dr_priv *priv = dr_priv(s);

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Baofeng");
	snprintf(id->backend_id, sizeof(id->backend_id), "dr1801uv");

	if (priv && priv->dev.model_id[0]) {
		snprintf(id->model, sizeof(id->model), "%s", priv->dev.model_id);
	} else if (priv && priv->image.have) {
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->image.model_name);
	} else {
		snprintf(id->model, sizeof(id->model), "(offline)");
	}
	return 0;
}

struct prog_ud {
	cps_progress_fn cb;
	void *ud;
};

static void map_progress(unsigned long done, unsigned long total, void *ud)
{
	struct prog_ud *p = ud;
	if (p && p->cb)
		p->cb(done, total, "xfer", p->ud);
}

static int dr_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct dr_priv *priv = dr_priv(s);
	struct dr_image tmp;
	struct prog_ud pud = { .cb = cb, .ud = ud };

	if (!priv || priv->dev.fd < 0)
		return -1;

	dr_image_init(&tmp);
	if (dr_image_alloc(&tmp) != 0)
		return -1;
	if (dr_read_codeplug(&priv->dev, tmp.data, DR_IMAGE_SIZE, map_progress,
			     &pud) != 0) {
		dr_image_free(&tmp);
		return -1;
	}
	tmp.have = 1;
	snprintf(tmp.model_name, sizeof(tmp.model_name), "DR-1801UV");
	dr_image_steal(&priv->image, &tmp);
	return 0;
}

static int dr_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct dr_priv *priv = dr_priv(s);
	struct prog_ud pud = { .cb = cb, .ud = ud };

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	return dr_write_codeplug(&priv->dev, priv->image.data, DR_IMAGE_SIZE,
				 map_progress, &pud);
}

static int dr_preserve_contacts_from_radio(struct dr_priv *priv)
{
	uint8_t *tmp;
	struct prog_ud pud = { 0 };

	if (!priv || priv->dev.fd < 0 || !priv->image.have || !priv->image.data)
		return -1;
	if ((uint64_t)DR_ADDR_CONTACT_BANK + DR_CONTACT_BANK_SIZE > DR_IMAGE_SIZE)
		return -1;
	tmp = malloc(DR_IMAGE_SIZE);
	if (!tmp)
		return -1;
	if (dr_read_codeplug(&priv->dev, tmp, DR_IMAGE_SIZE, map_progress, &pud) != 0) {
		free(tmp);
		return -1;
	}
	memcpy(priv->image.data + DR_ADDR_CONTACT_BANK, tmp + DR_ADDR_CONTACT_BANK,
	       DR_CONTACT_BANK_SIZE);
	free(tmp);
	return 0;
}

static int dr_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			  void *ud)
{
	struct dr_priv *priv = dr_priv(s);

	if (!priv || priv->dev.fd < 0 || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "dr1801uv: preserving radio contact DB (--no-contacts)\n");
		if (dr_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "dr1801uv: failed to read contacts from radio\n");
			return -1;
		}
	}
	return dr_write_all(s, cb, ud);
}

static int dr_import_file(struct cps_session *s, const char *path)
{
	struct dr_priv *priv = dr_priv(s);
	if (!priv || !path)
		return -1;
	if (!path_is_d18cp(path)) {
		fprintf(stderr, "dr1801uv: supported import is .d18cp\n");
		return -1;
	}
	return dr_image_load(&priv->image, path);
}

static int dr_export_file(struct cps_session *s, const char *path)
{
	struct dr_priv *priv = dr_priv(s);
	if (!priv || !path || !priv->image.have)
		return -1;
	if (!path_is_d18cp(path)) {
		fprintf(stderr, "dr1801uv: supported export is .d18cp\n");
		return -1;
	}
	return dr_image_save(&priv->image, path);
}

static int dr_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct dr_priv *priv = dr_priv(s);
	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No codeplug loaded");
		return 0;
	}
	return 1;
}

static int dr_list_channels(struct cps_session *s, struct cps_channel *out,
			    size_t cap)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_list_channels(&priv->image, out, cap) : -1;
}

static int dr_get_channel(struct cps_session *s, int number,
			  struct cps_channel *out)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_get_channel(&priv->image, number, out) : -1;
}

static int dr_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_put_channel(&priv->image, in) : -1;
}

static int dr_list_contacts(struct cps_session *s, struct cps_contact *out,
			    size_t cap)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int dr_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_put_contact(&priv->image, in) : -1;
}

static int dr_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_list_zones(&priv->image, out, cap) : -1;
}

static int dr_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_get_zone(&priv->image, number, out) : -1;
}

static int dr_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_put_zone(&priv->image, in) : -1;
}

static int dr_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int dr_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_put_scan_list(&priv->image, in) : -1;
}

static int dr_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int dr_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct dr_priv *priv = dr_priv(s);
	return priv ? dr_cp_put_rx_group(&priv->image, in) : -1;
}

const struct cps_backend cps_backend_dr1801uv = {
	.id = "dr1801uv",
	.display_name = "Baofeng DR-1801UV",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RX_GROUPS,
	.probe = dr_probe_wrap,
	.open = dr_open_wrap,
	.close = dr_close_wrap,
	.connect = dr_connect,
	.identify = dr_identify_wrap,
	.read_all = dr_read_all,
	.write_all = dr_write_all,
	.write_parts = dr_write_parts,
	.import_file = dr_import_file,
	.export_file = dr_export_file,
	.write_allowed = dr_write_allowed,
	.list_channels = dr_list_channels,
	.get_channel = dr_get_channel,
	.put_channel = dr_put_channel,
	.list_contacts = dr_list_contacts,
	.put_contact = dr_put_contact,
	.list_zones = dr_list_zones,
	.get_zone = dr_get_zone,
	.put_zone = dr_put_zone,
	.list_scan_lists = dr_list_scan_lists,
	.put_scan_list = dr_put_scan_list,
	.list_rx_groups = dr_list_rx_groups,
	.put_rx_group = dr_put_rx_group,
};
