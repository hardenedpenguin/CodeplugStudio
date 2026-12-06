#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "codeplug.h"
#include "image.h"
#include "protocol.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_gd73;

struct gd_priv {
	struct gd73_dev *dev;
	struct gd73_image image;
	char path[64];
	int in_prog;
};

static struct gd_priv *gd_priv(struct cps_session *s)
{
	return s ? (struct gd_priv *)s->priv : NULL;
}

static int path_is_g73cp(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 6 && strcasecmp(path + n - 6, ".g73cp") == 0;
}

static void refresh_model_from_image(struct gd73_image *img)
{
	const uint8_t *p;
	char name[32];

	if (!img || !img->have)
		return;
	/* InformationElement.modelName @ 0x0021, 8 unicode chars */
	p = gd73_image_ptr(img, 0x0021, 16);
	if (!p)
		return;
	gd_read_unicode(p, 8, name, sizeof(name));
	if (name[0])
		snprintf(img->model_name, sizeof(img->model_name), "%s", name);
}

static int gd_probe(char *dev_out, size_t dev_out_sz)
{
	if (gd73_probe() != 0)
		return -1;
	if (dev_out && dev_out_sz)
		snprintf(dev_out, dev_out_sz, "usb:%04x:%04x", GD73_VID, GD73_PID);
	return 0;
}

static int gd_open(struct cps_session **out, const char *device)
{
	struct cps_session *s;
	struct gd_priv *priv;
	int offline = device && strcmp(device, "-") == 0;

	s = calloc(1, sizeof(*s));
	priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		return -1;
	}
	gd73_image_init(&priv->image);
	s->backend = &cps_backend_gd73;
	s->fd = -1;
	s->priv = priv;

	if (!offline) {
		priv->dev = gd73_open();
		if (!priv->dev) {
			free(priv);
			free(s);
			return -1;
		}
		if (gd73_enter_program(priv->dev) != 0) {
			gd73_close(priv->dev);
			free(priv);
			free(s);
			return -1;
		}
		priv->in_prog = 1;
		snprintf(priv->path, sizeof(priv->path), "%s",
			 device && device[0] ? device : "usb:1206:0227");
	}

	*out = s;
	return 0;
}

static void gd_close(struct cps_session *s)
{
	struct gd_priv *priv = gd_priv(s);
	if (!s)
		return;
	if (priv) {
		if (priv->dev)
			gd73_close(priv->dev);
		gd73_image_free(&priv->image);
		free(priv);
	}
	free(s);
}

static int gd_connect(struct cps_session *s, const char *device)
{
	struct gd_priv *priv = gd_priv(s);

	if (!priv || !device)
		return -1;
	if (priv->dev) {
		gd73_close(priv->dev);
		priv->dev = NULL;
		priv->in_prog = 0;
	}
	priv->dev = gd73_open();
	if (!priv->dev)
		return -1;
	if (gd73_enter_program(priv->dev) != 0) {
		gd73_close(priv->dev);
		priv->dev = NULL;
		return -1;
	}
	priv->in_prog = 1;
	snprintf(priv->path, sizeof(priv->path), "%s", device);
	return 0;
}

static int gd_identify(struct cps_session *s, struct cps_identity *id)
{
	struct gd_priv *priv = gd_priv(s);

	if (!s || !id)
		return -1;
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Radioddity");
	snprintf(id->backend_id, sizeof(id->backend_id), "gd73");

	if (priv && priv->image.have && priv->image.model_name[0]) {
		snprintf(id->model, sizeof(id->model), "%s",
			 priv->image.model_name);
	} else if (priv && priv->dev) {
		snprintf(id->model, sizeof(id->model), "GD-73");
	} else {
		snprintf(id->model, sizeof(id->model), "(offline)");
	}
	return 0;
}

static int dump_codeplug(struct gd73_dev *dev, struct gd73_image *img,
			 cps_progress_fn cb, void *ud)
{
	struct gd73_image tmp;
	unsigned long total = GD73_IMAGE_SIZE / GD73_BLOCK;
	unsigned long done = 0;

	gd73_image_init(&tmp);
	if (gd73_image_alloc(&tmp) != 0)
		return -1;

	if (gd73_read_start(dev) != 0) {
		gd73_image_free(&tmp);
		return -1;
	}

	for (uint32_t addr = 0; addr < GD73_IMAGE_SIZE; addr += GD73_BLOCK) {
		if (gd73_read_block(dev, addr, tmp.data + addr) != 0) {
			(void)gd73_read_finish(dev);
			gd73_image_free(&tmp);
			return -1;
		}
		done++;
		if (cb)
			cb(done, total, "read", ud);
	}

	if (gd73_read_finish(dev) != 0) {
		gd73_image_free(&tmp);
		return -1;
	}

	tmp.have = 1;
	refresh_model_from_image(&tmp);
	gd73_image_steal(img, &tmp);
	return 0;
}

static int write_codeplug(struct gd73_dev *dev, const struct gd73_image *img,
			  cps_progress_fn cb, void *ud)
{
	unsigned long total = GD73_IMAGE_SIZE / GD73_BLOCK;
	unsigned long done = 0;

	if (!img || !img->have || !img->data)
		return -1;

	for (uint32_t addr = 0; addr < GD73_IMAGE_SIZE; addr += GD73_BLOCK) {
		if (gd73_write_block(dev, addr, img->data + addr) != 0)
			return -1;
		done++;
		if (cb)
			cb(done, total, "write", ud);
	}
	return 0;
}

static int gd_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct gd_priv *priv = gd_priv(s);
	if (!priv || !priv->dev)
		return -1;
	if (!priv->in_prog && gd73_enter_program(priv->dev) != 0)
		return -1;
	priv->in_prog = 1;
	return dump_codeplug(priv->dev, &priv->image, cb, ud);
}

static int gd_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct gd_priv *priv = gd_priv(s);
	if (!priv || !priv->dev || !priv->image.have)
		return -1;
	if (!priv->in_prog && gd73_enter_program(priv->dev) != 0)
		return -1;
	priv->in_prog = 1;
	return write_codeplug(priv->dev, &priv->image, cb, ud);
}

static int gd_preserve_contacts_from_radio(struct gd_priv *priv)
{
	uint32_t start, end, addr;

	if (!priv || !priv->dev || !priv->image.have || !priv->image.data)
		return -1;
	start = GD73_ADDR_CONTACTS - (GD73_ADDR_CONTACTS % GD73_BLOCK);
	end = GD73_ADDR_CONTACTS + GD73_CONTACT_BANK_SIZE;
	end = (end + GD73_BLOCK - 1u) / GD73_BLOCK * GD73_BLOCK;
	if (end > GD73_IMAGE_SIZE)
		end = GD73_IMAGE_SIZE;

	if (!priv->in_prog && gd73_enter_program(priv->dev) != 0)
		return -1;
	priv->in_prog = 1;
	if (gd73_read_start(priv->dev) != 0)
		return -1;
	for (addr = start; addr < end; addr += GD73_BLOCK) {
		if (gd73_read_block(priv->dev, addr, priv->image.data + addr) != 0) {
			(void)gd73_read_finish(priv->dev);
			return -1;
		}
	}
	if (gd73_read_finish(priv->dev) != 0)
		return -1;
	return 0;
}

static int gd_write_parts(struct cps_session *s, uint32_t io_mask, cps_progress_fn cb,
			  void *ud)
{
	struct gd_priv *priv = gd_priv(s);

	if (!priv || !priv->dev || !priv->image.have)
		return -1;
	if (!(io_mask & CPS_IO_CONTACTS)) {
		fprintf(stderr, "gd73: preserving radio contact DB (--no-contacts)\n");
		if (gd_preserve_contacts_from_radio(priv) != 0) {
			fprintf(stderr, "gd73: failed to read contacts from radio\n");
			return -1;
		}
	}
	return gd_write_all(s, cb, ud);
}

static int gd_import_file(struct cps_session *s, const char *path)
{
	struct gd_priv *priv = gd_priv(s);
	if (!priv || !path)
		return -1;
	if (!path_is_g73cp(path)) {
		fprintf(stderr, "gd73: supported import is .g73cp\n");
		return -1;
	}
	return gd73_image_load(&priv->image, path);
}

static int gd_export_file(struct cps_session *s, const char *path)
{
	struct gd_priv *priv = gd_priv(s);
	if (!priv || !path || !priv->image.have)
		return -1;
	if (!path_is_g73cp(path)) {
		fprintf(stderr, "gd73: supported export is .g73cp\n");
		return -1;
	}
	return gd73_image_save(&priv->image, path);
}

static int gd_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct gd_priv *priv = gd_priv(s);
	if (!priv || !priv->image.have) {
		if (err && err_sz)
			snprintf(err, err_sz, "No codeplug loaded");
		return 0;
	}
	return 1;
}

static int gd_list_channels(struct cps_session *s, struct cps_channel *out,
			    size_t cap)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_list_channels(&priv->image, out, cap) : -1;
}

static int gd_get_channel(struct cps_session *s, int number,
			  struct cps_channel *out)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_get_channel(&priv->image, number, out) : -1;
}

static int gd_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_put_channel(&priv->image, in) : -1;
}

static int gd_list_contacts(struct cps_session *s, struct cps_contact *out,
			    size_t cap)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_list_contacts(&priv->image, out, cap) : -1;
}

static int gd_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_put_contact(&priv->image, in) : -1;
}

static int gd_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_list_zones(&priv->image, out, cap) : -1;
}

static int gd_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_get_zone(&priv->image, number, out) : -1;
}

static int gd_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_put_zone(&priv->image, in) : -1;
}

static int gd_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_list_scan_lists(&priv->image, out, cap) : -1;
}

static int gd_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_put_scan_list(&priv->image, in) : -1;
}

static int gd_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_list_rx_groups(&priv->image, out, cap) : -1;
}

static int gd_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct gd_priv *priv = gd_priv(s);
	return priv ? gd73_cp_put_rx_group(&priv->image, in) : -1;
}

const struct cps_backend cps_backend_gd73 = {
	.id = "gd73",
	.display_name = "Radioddity GD-73",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RX_GROUPS,
	.probe = gd_probe,
	.open = gd_open,
	.close = gd_close,
	.connect = gd_connect,
	.identify = gd_identify,
	.read_all = gd_read_all,
	.write_all = gd_write_all,
	.write_parts = gd_write_parts,
	.import_file = gd_import_file,
	.export_file = gd_export_file,
	.write_allowed = gd_write_allowed,
	.list_channels = gd_list_channels,
	.get_channel = gd_get_channel,
	.put_channel = gd_put_channel,
	.list_contacts = gd_list_contacts,
	.put_contact = gd_put_contact,
	.list_zones = gd_list_zones,
	.get_zone = gd_get_zone,
	.put_zone = gd_put_zone,
	.list_scan_lists = gd_list_scan_lists,
	.put_scan_list = gd_put_scan_list,
	.list_rx_groups = gd_list_rx_groups,
	.put_rx_group = gd_put_rx_group,
};
