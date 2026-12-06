#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_userdb.h"
#include "cps_util.h"

#include "callsigndb.h"
#include "codeplug.h"
#include "image.h"
#include "protocol.h"
#include "schema.h"
#include "schema_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

const struct cps_backend cps_backend_anytone;

struct at_priv {
	struct at_image image;
	int have_image;
	unsigned chunk_size;
	char radio_model[8]; /* last identify, for write_allowed */
	struct at_schema *schema; /* lazy-loaded for optional settings */
	uint32_t io_mask; /* active parts for in-flight dump/restore */
	uint32_t io_loaded; /* parts present in image after last read/import */
};

/* Anytone USB CDC ACM IDs (from qdmr / AnyTone_CPS). */
static const struct cps_usb_id at_ids[] = {
	{ 0x28e9, 0x018a }, /* GD32 handhelds */
	{ 0x2e3c, 0x5740 }, /* STM32 / some D578 */
};

static struct at_priv *at_priv(struct cps_session *s)
{
	return s ? (struct at_priv *)s->priv : NULL;
}

/* cps_* names are 32 bytes; AT_* names are AT_NAME_LEN (17). Truncate safely. */
static void at_copy_name(char *dst, size_t dst_sz, const char *src)
{
	if (!dst || dst_sz == 0)
		return;
	snprintf(dst, dst_sz, "%.*s", (int)dst_sz - 1, src ? src : "");
}

static void at_drop_schema(struct at_priv *priv)
{
	if (!priv)
		return;
	at_schema_free(priv->schema);
	priv->schema = NULL;
}

static int path_is_json(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 5 && strcasecmp(path + n - 5, ".json") == 0;
}

static int at_probe(char *dev_out, size_t dev_out_sz);

static int with_program_mode(int fd, int (*fn)(int fd, void *ctx), void *ctx)
{
	if (at_enter_program(fd) != 0)
		return -1;
	int rc = fn(fd, ctx);
	if (at_leave_program(fd) != 0 && rc == 0)
		rc = -1;
	return rc;
}

/* END reboots the radio and invalidates the ACM handle — always drop it. */
static void at_drop_fd(struct cps_session *s)
{
	if (!s || s->fd < 0)
		return;
	cps_serial_close(s->fd);
	s->fd = -1;
}

/*
 * AnyTone END reboots the radio and tears down the USB ACM. Wait for the old
 * node to vanish, then for a matching ACM to reappear (often 10–20s).
 */
static int at_wait_usb_reconnect(char *dev_out, size_t dev_out_sz)
{
	char path[128];
	int saw_gone = 0;

	for (int i = 0; i < 60; i++) {
		if (at_probe(path, sizeof(path)) != 0) {
			saw_gone = 1;
			break;
		}
		usleep(100000);
	}
	if (!saw_gone) {
		/* Node never disappeared — still give the radio time to reboot. */
		usleep(2000000);
	}

	for (int i = 0; i < 150; i++) {
		if (at_probe(path, sizeof(path)) == 0 &&
		    cps_serial_wait_device(path, 300) == 0) {
			if (dev_out && dev_out_sz)
				snprintf(dev_out, dev_out_sz, "%s", path);
			/* Firmware is not ready the instant the ACM enumerates. */
			usleep(750000);
			return 0;
		}
		usleep(200000);
	}
	return -1;
}

static int at_reopen(struct cps_session *s)
{
	char path[128];

	if (!s)
		return -1;
	if (s->fd >= 0) {
		cps_serial_close(s->fd);
		s->fd = -1;
	}
	if (at_wait_usb_reconnect(path, sizeof(path)) != 0)
		return -1;
	s->fd = cps_serial_open(path, 115200);
	return s->fd < 0 ? -1 : 0;
}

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
	int offline = 0;
	int fd = -1;

	if (device && strcmp(device, "-") == 0)
		offline = 1;

	if (!offline) {
		if (!device || !device[0]) {
			if (at_probe(path, sizeof(path)) != 0) {
				if (at_wait_usb_reconnect(path, sizeof(path)) != 0)
					return -1;
			}
			device = path;
		}
		/* Baud ignored on ACM; 115200 matches AnyTone_CPS. */
		fd = cps_serial_open(device, 115200);
		if (fd < 0) {
			/* Prior PROGRAM/END may still be reconnecting. */
			if (at_wait_usb_reconnect(path, sizeof(path)) != 0)
				return -1;
			device = path;
			fd = cps_serial_open(device, 115200);
			if (fd < 0)
				return -1;
		}
	}

	struct cps_session *s = calloc(1, sizeof(*s));
	struct at_priv *priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		if (fd >= 0)
			cps_serial_close(fd);
		return -1;
	}

	at_image_init(&priv->image);
	priv->chunk_size = AT_READ_CHUNK_MAX;
	s->backend = &cps_backend_anytone;
	s->fd = fd;
	s->priv = priv;
	*out = s;
	return 0;
}

static void at_close(struct cps_session *s)
{
	if (!s)
		return;
	if (s->fd >= 0)
		cps_serial_close(s->fd);
	if (s->priv) {
		struct at_priv *priv = at_priv(s);
		at_image_free(&priv->image);
		at_schema_free(priv->schema);
		free(priv);
	}
	free(s);
}

static int at_connect(struct cps_session *s, const char *device)
{
	char path[128];

	if (!s)
		return -1;
	if (!device || !device[0]) {
		if (at_probe(path, sizeof(path)) != 0) {
			/* Common after a prior END while the radio is rebooting. */
			if (at_wait_usb_reconnect(path, sizeof(path)) != 0)
				return -1;
		} else {
			(void)cps_serial_wait_device(path, 3000);
		}
		device = path;
	}
	at_drop_fd(s);
	s->fd = cps_serial_open(device, 115200);
	if (s->fd < 0) {
		if (at_wait_usb_reconnect(path, sizeof(path)) != 0)
			return -1;
		s->fd = cps_serial_open(path, 115200);
	}
	return s->fd < 0 ? -1 : 0;
}

struct at_id_ctx {
	struct at_radio_info info;
};

static int do_identify(int fd, void *ctx)
{
	struct at_id_ctx *c = ctx;
	return at_identify(fd, &c->info);
}

static int at_identify_session(struct cps_session *s, struct cps_identity *id)
{
	struct at_priv *priv = at_priv(s);
	struct at_id_ctx ctx;

	if (!s || !id)
		return -1;

	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "Anytone");
	snprintf(id->backend_id, sizeof(id->backend_id), "anytone");

	if (s->fd < 0) {
		if (priv && priv->have_image) {
			snprintf(id->model, sizeof(id->model), "%s", priv->image.model);
			snprintf(id->firmware, sizeof(id->firmware), "%s",
				 priv->image.fw_version);
			return 0;
		}
		snprintf(id->model, sizeof(id->model), "(offline)");
		return 0;
	}

	if (with_program_mode(s->fd, do_identify, &ctx) != 0) {
		at_drop_fd(s);
		return -1;
	}
	at_drop_fd(s);

	if (priv)
		snprintf(priv->radio_model, sizeof(priv->radio_model), "%s", ctx.info.model);

	snprintf(id->model, sizeof(id->model), "%s", ctx.info.model);
	snprintf(id->firmware, sizeof(id->firmware), "%s", ctx.info.version);
	return 0;
}

struct at_progress_ctx {
	cps_progress_fn cb;
	void *ud;
};

static void at_progress_adapt(uint64_t done, uint64_t total, void *ud)
{
	struct at_progress_ctx *p = ud;
	if (p && p->cb)
		p->cb((unsigned long)done, (unsigned long)total, "memory", p->ud);
}

struct at_dump_ctx {
	struct at_priv *priv;
	cps_progress_fn cb;
	void *ud;
};

static int do_dump(int fd, void *ctx)
{
	struct at_dump_ctx *c = ctx;
	struct at_radio_info info;
	struct at_progress_ctx pctx = { .cb = c->cb, .ud = c->ud };
	size_t nreg = 0, nfilt = 0;
	const struct at_region *regs;
	struct at_region *filt = NULL;
	uint32_t mask = c->priv->io_mask ? c->priv->io_mask : CPS_IO_ALL;
	int merge = c->priv->have_image && c->priv->image.nseg > 0;

	if (at_identify(fd, &info) != 0)
		return -1;

	regs = at_regions_for_model(info.model, &nreg);
	if (!regs || nreg == 0)
		return -1;

	filt = malloc(nreg * sizeof(*filt));
	if (!filt)
		return -1;
	nfilt = at_regions_filter(regs, nreg, mask, filt, nreg);
	if (nfilt == 0) {
		free(filt);
		return -1;
	}

	if (!merge) {
		at_image_free(&c->priv->image);
		at_image_init(&c->priv->image);
		c->priv->io_loaded = 0;
	} else {
		/* Replace only the parts being re-read. */
		at_image_drop_parts(&c->priv->image, mask);
	}

	memcpy(c->priv->image.model, info.model, sizeof(c->priv->image.model));
	memcpy(c->priv->image.fw_version, info.version,
	       sizeof(c->priv->image.fw_version));
	c->priv->image.bands = info.bands;
	snprintf(c->priv->radio_model, sizeof(c->priv->radio_model), "%s", info.model);

	if (at_dump_regions(fd, filt, nfilt, &c->priv->image, c->priv->chunk_size,
			    at_progress_adapt, &pctx) != 0) {
		free(filt);
		return -1;
	}
	free(filt);

	c->priv->have_image = 1;
	c->priv->io_loaded |= mask;
	at_drop_schema(c->priv);
	return 0;
}

static int at_read_parts(struct cps_session *s, uint32_t io_mask,
			 cps_progress_fn cb, void *ud)
{
	struct at_priv *priv = at_priv(s);
	struct at_dump_ctx ctx;

	if (!s || !priv)
		return -1;
	if (!io_mask)
		io_mask = CPS_IO_ALL;

	priv->io_mask = io_mask;
	ctx.priv = priv;
	ctx.cb = cb;
	ctx.ud = ud;

	for (int attempt = 0; attempt < 3; attempt++) {
		if (s->fd < 0 && at_connect(s, NULL) != 0)
			return -1;
		if (with_program_mode(s->fd, do_dump, &ctx) == 0) {
			at_drop_fd(s);
			priv->io_mask = 0;
			return 0;
		}
		at_drop_fd(s);
		if (attempt == 2)
			break;
		if (at_reopen(s) != 0) {
			priv->io_mask = 0;
			return -1;
		}
	}
	priv->io_mask = 0;
	return -1;
}

static int at_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	return at_read_parts(s, CPS_IO_ALL, cb, ud);
}

static int at_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct at_priv *priv = at_priv(s);
	struct at_id_ctx ctx;

	if (!priv || !priv->have_image) {
		if (err && err_sz)
			snprintf(err, err_sz, "no ATCP image loaded");
		return -1;
	}
	if (priv->image.nseg == 0) {
		if (err && err_sz)
			snprintf(err, err_sz, "ATCP image has no segments");
		return -1;
	}

	/*
	 * After Read, radio_model is already known and END left the ACM dead.
	 * Skip a live identify (another PROGRAM/END) — just drop any stale fd
	 * so Write reconnects before restore.
	 */
	if (priv->radio_model[0]) {
		at_drop_fd(s);
		if (strcmp(priv->radio_model, priv->image.model) != 0) {
			if (err && err_sz) {
				snprintf(err, err_sz,
					 "model mismatch: radio=%s image=%s (use --force to override)",
					 priv->radio_model, priv->image.model);
			}
			return -1;
		}
		return 0;
	}

	/* File import → write: identify once to confirm model, then drop fd. */
	for (int attempt = 0; attempt < 3; attempt++) {
		if (s->fd < 0 && at_connect(s, NULL) != 0) {
			if (err && err_sz)
				snprintf(err, err_sz, "no radio device open");
			return -1;
		}
		if (with_program_mode(s->fd, do_identify, &ctx) == 0) {
			at_drop_fd(s);
			snprintf(priv->radio_model, sizeof(priv->radio_model), "%s",
				 ctx.info.model);
			if (strcmp(ctx.info.model, priv->image.model) != 0) {
				if (err && err_sz) {
					snprintf(err, err_sz,
						 "model mismatch: radio=%s image=%s (use --force to override)",
						 ctx.info.model, priv->image.model);
				}
				return -1;
			}
			return 0;
		}
		at_drop_fd(s);
		if (attempt == 2)
			break;
		if (at_reopen(s) != 0)
			break;
	}
	if (err && err_sz)
		snprintf(err, err_sz, "identify failed during write check");
	return -1;
}

struct at_restore_ctx {
	struct at_priv *priv;
	cps_progress_fn cb;
	void *ud;
	uint32_t io_mask;
};

static int do_restore(int fd, void *ctx)
{
	struct at_restore_ctx *c = ctx;
	struct at_progress_ctx pctx = { .cb = c->cb, .ud = c->ud };
	uint32_t mask = c->io_mask ? c->io_mask : CPS_IO_ALL;
	return at_restore_image_parts(fd, &c->priv->image, mask, at_progress_adapt,
				      &pctx);
}

static int at_write_parts(struct cps_session *s, uint32_t io_mask,
			  cps_progress_fn cb, void *ud)
{
	struct at_priv *priv = at_priv(s);
	struct at_restore_ctx ctx;

	if (!s || !priv || !priv->have_image)
		return -1;
	if (!io_mask)
		io_mask = CPS_IO_ALL;

	ctx.priv = priv;
	ctx.cb = cb;
	ctx.ud = ud;
	ctx.io_mask = io_mask;

	for (int attempt = 0; attempt < 3; attempt++) {
		if (s->fd < 0 && at_connect(s, NULL) != 0)
			return -1;
		if (with_program_mode(s->fd, do_restore, &ctx) == 0) {
			at_drop_fd(s);
			return 0;
		}
		at_drop_fd(s);
		if (attempt == 2)
			break;
		if (at_reopen(s) != 0)
			return -1;
	}
	return -1;
}

static int at_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	return at_write_parts(s, CPS_IO_ALL, cb, ud);
}

struct at_csdb_write_ctx {
	struct at_image *img;
	cps_progress_fn cb;
	void *ud;
};

static int do_csdb_write(int fd, void *ctx)
{
	struct at_csdb_write_ctx *c = ctx;
	struct at_progress_ctx pctx = { .cb = c->cb, .ud = c->ud };
	return at_restore_image(fd, c->img, at_progress_adapt, &pctx);
}

static int at_write_callsign_db(struct cps_session *s, const char *users_json_path,
				const struct cps_callsign_db_opts *opts,
				cps_progress_fn cb, void *ud)
{
	struct at_priv *priv = at_priv(s);
	struct cps_userdb db;
	struct at_image img;
	struct at_radio_info info;
	struct at_csdb_write_ctx wctx;
	struct cps_callsign_db_opts o = { 0 };
	char model[16];
	size_t maxn, loaded, after_country, after_near, to_write;
	int rc = -1;

	if (!s || !priv || !users_json_path || !users_json_path[0])
		return -1;
	if (opts)
		o = *opts;

	cps_userdb_init(&db);
	if (cps_userdb_load_json(&db, users_json_path) != 0) {
		fprintf(stderr, "anytone: failed to load user DB '%s'\n",
			users_json_path);
		return -1;
	}
	loaded = db.count;

	if (o.country && o.country[0]) {
		cps_userdb_filter_country(&db, o.country);
		after_country = db.count;
		if (after_country == 0) {
			fprintf(stderr,
				"anytone: no callsigns match country filter '%s' "
				"(loaded %zu)\n",
				o.country, loaded);
			cps_userdb_free(&db);
			return -1;
		}
	} else {
		after_country = loaded;
	}

	/* Prefer nearest IDs when requested, then clip, then re-sort by ID for index. */
	if (o.near_id)
		cps_userdb_sort_near(&db, o.near_id);
	else
		cps_userdb_sort_by_id(&db);
	after_near = db.count;

	/* Identify live model for layout selection. */
	if (s->fd < 0 && at_connect(s, NULL) != 0) {
		cps_userdb_free(&db);
		return -1;
	}
	{
		struct at_id_ctx ictx;

		memset(&ictx, 0, sizeof(ictx));
		if (with_program_mode(s->fd, do_identify, &ictx) != 0) {
			at_drop_fd(s);
			cps_userdb_free(&db);
			return -1;
		}
		info = ictx.info;
		snprintf(model, sizeof(model), "%s", info.model);
		snprintf(priv->radio_model, sizeof(priv->radio_model), "%s",
			 info.model);
	}
	at_drop_fd(s);

	maxn = at_callsigndb_max_entries(model);
	if (maxn == 0) {
		fprintf(stderr, "anytone: callsign DB not supported for model %s\n",
			model);
		cps_userdb_free(&db);
		return -1;
	}

	to_write = after_near;
	if (o.limit && o.limit < to_write)
		to_write = o.limit;
	if (to_write > maxn) {
		fprintf(stderr,
			"anytone: selection has %zu entries; radio %s holds %zu — "
			"writing first %zu",
			after_near, model, maxn, maxn);
		if (o.near_id)
			fprintf(stderr, " (nearest to %u)", o.near_id);
		fputc('\n', stderr);
		to_write = maxn;
	}
	cps_userdb_truncate(&db, to_write);
	/* Index requires ascending IDs regardless of --near selection order. */
	cps_userdb_sort_by_id(&db);

	fprintf(stderr,
		"anytone: callsign DB %s — loaded %zu",
		at_model_friendly(model), loaded);
	if (o.country && o.country[0])
		fprintf(stderr, ", country '%s' → %zu", o.country, after_country);
	if (o.near_id)
		fprintf(stderr, ", near %u", o.near_id);
	fprintf(stderr, ", writing %zu / capacity %zu\n", db.count, maxn);

	if (db.count == 0) {
		fprintf(stderr, "anytone: nothing to write\n");
		cps_userdb_free(&db);
		return -1;
	}

	at_image_init(&img);
	if (cb)
		cb(0, 1, "encode", ud);
	if (at_callsigndb_encode(&img, model, db.users, db.count) != 0) {
		fprintf(stderr, "anytone: callsign DB encode failed\n");
		at_image_free(&img);
		cps_userdb_free(&db);
		return -1;
	}
	cps_userdb_free(&db);

	wctx.img = &img;
	wctx.cb = cb;
	wctx.ud = ud;

	for (int attempt = 0; attempt < 3; attempt++) {
		if (s->fd < 0 && at_connect(s, NULL) != 0)
			break;
		if (with_program_mode(s->fd, do_csdb_write, &wctx) == 0) {
			rc = 0;
			at_drop_fd(s);
			break;
		}
		at_drop_fd(s);
		if (attempt == 2)
			break;
		if (at_reopen(s) != 0)
			break;
	}

	at_image_free(&img);
	return rc;
}

static int at_import_file(struct cps_session *s, const char *path)
{
	struct at_priv *priv = at_priv(s);
	if (!priv || !path)
		return -1;

	if (path_is_json(path)) {
		/* Structured JSON needs an existing ATCP base to patch into. */
		if (!priv->have_image) {
			fprintf(stderr,
				"anytone JSON import requires a loaded .atcp base "
				"(import the ATCP first, or use ATCP files)\n");
			return -1;
		}
		struct at_codeplug cp;
		size_t got = 0;
		char *json = NULL;
		FILE *f = fopen(path, "rb");
		if (!f)
			return -1;
		if (fseek(f, 0, SEEK_END) != 0) {
			fclose(f);
			return -1;
		}
		long sz = ftell(f);
		if (sz < 0) {
			fclose(f);
			return -1;
		}
		rewind(f);
		json = malloc((size_t)sz + 1);
		if (!json) {
			fclose(f);
			return -1;
		}
		got = fread(json, 1, (size_t)sz, f);
		fclose(f);
		json[got] = '\0';

		at_codeplug_init(&cp);
		if (at_codeplug_from_json(&cp, json) != 0) {
			free(json);
			at_codeplug_free(&cp);
			return -1;
		}
		free(json);
		if (at_codeplug_to_image(&cp, &priv->image) != 0) {
			at_codeplug_free(&cp);
			return -1;
		}
		at_codeplug_free(&cp);
		return 0;
	}

	at_image_free(&priv->image);
	at_image_init(&priv->image);
	if (at_image_load(&priv->image, path) != 0)
		return -1;
	priv->have_image = 1;
	priv->io_loaded = 0;
	for (uint32_t i = 0; i < priv->image.nseg; i++)
		priv->io_loaded |= at_addr_io_part(priv->image.segs[i].addr);
	at_drop_schema(priv);
	return 0;
}

static int at_export_file(struct cps_session *s, const char *path)
{
	struct at_priv *priv = at_priv(s);
	if (!priv || !priv->have_image || !path)
		return -1;

	if (path_is_json(path)) {
		struct at_codeplug cp;
		char *json;
		int rc;

		at_codeplug_init(&cp);
		if (at_codeplug_from_image(&cp, &priv->image) != 0) {
			at_codeplug_free(&cp);
			return -1;
		}
		json = at_codeplug_to_json(&cp);
		at_codeplug_free(&cp);
		if (!json)
			return -1;
		rc = cps_write_file(path, json, strlen(json));
		free(json);
		return rc;
	}

	return at_image_save(&priv->image, path);
}

static uint16_t at_tone_to_cps(double ctcss, uint16_t dcs)
{
	if (ctcss > 0.0)
		return (uint16_t)(ctcss * 10.0 + 0.5);
	if (dcs)
		return (uint16_t)(0x8000u | (dcs & 0x1fffu));
	return 0;
}

static void at_tone_from_cps(uint16_t word, double *ctcss, uint16_t *dcs)
{
	*ctcss = 0;
	*dcs = 0;
	if (!word)
		return;
	if (word & 0x8000u)
		*dcs = (uint16_t)(word & 0x1fffu);
	else
		*ctcss = word / 10.0;
}

static void at_ch_to_cps(const struct at_channel *in, struct cps_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->number = in->index + 1;
	snprintf(out->name, sizeof(out->name), "%s", in->name);
	out->rx_hz = in->rx_hz;
	out->tx_hz = in->tx_hz;
	out->rx_tone = at_tone_to_cps(in->rx_ctcss, in->rx_dcs);
	out->tx_tone = at_tone_to_cps(in->tx_ctcss, in->tx_dcs);
	out->tx_power = in->power;
	out->modulation = in->mode;
	out->bandwidth = in->bandwidth_wide ? 0 : 1;
	out->empty = 0;
	out->contact = in->contact_index >= 0 ? in->contact_index + 1 : 0;
	out->radio_id = in->radio_id_index >= 0 ? in->radio_id_index + 1 : 0;
	out->scan_list = in->scan_list_index >= 0 ? in->scan_list_index + 1 : 0;
	out->rx_group = in->rx_group_index >= 0 ? in->rx_group_index + 1 : 0;
	out->color_code = in->color_code;
	out->timeslot = in->timeslot ? in->timeslot : 1;
	out->rx_only = in->rx_only;
	out->admit = in->admit & 0x0f;
}

static void at_ch_from_cps(const struct cps_channel *in, struct at_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->index = in->number - 1;
	at_copy_name(out->name, sizeof(out->name), in->name);
	out->rx_hz = in->rx_hz;
	out->tx_hz = in->tx_hz;
	at_tone_from_cps(in->rx_tone, &out->rx_ctcss, &out->rx_dcs);
	at_tone_from_cps(in->tx_tone, &out->tx_ctcss, &out->tx_dcs);
	out->power = in->tx_power > 3 ? 3 : in->tx_power;
	out->mode = (uint8_t)(in->modulation < 0 ? 0 : (in->modulation > 3 ? 3 : in->modulation));
	out->bandwidth_wide = in->bandwidth ? 0 : 1;
	out->timeslot = in->timeslot == 2 ? 2 : 1;
	out->color_code = in->color_code > 15 ? 15 : in->color_code;
	out->rx_only = in->rx_only ? 1 : 0;
	out->admit = in->admit > 3 ? 0 : in->admit;
	out->contact_index = in->contact > 0 ? in->contact - 1 : -1;
	out->radio_id_index = in->radio_id > 0 ? in->radio_id - 1 : -1;
	out->scan_list_index = in->scan_list > 0 ? in->scan_list - 1 : -1;
	out->rx_group_index = in->rx_group > 0 ? in->rx_group - 1 : -1;
}

static int at_list_channels(struct cps_session *s, struct cps_channel *out, size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nchannels && (size_t)w < cap; i++)
		at_ch_to_cps(&cp.channels[i], &out[w++]);
	at_codeplug_free(&cp);
	return w;
}

static int at_get_channel(struct cps_session *s, int number, struct cps_channel *out)
{
	struct at_priv *priv = at_priv(s);
	struct at_channel ch;
	int rc;

	if (!priv || !priv->have_image || !out || number < 1)
		return -1;
	rc = at_channel_from_image(&priv->image, number - 1, &ch);
	if (rc < 0)
		return -1;
	if (rc == 1) {
		memset(out, 0, sizeof(*out));
		out->number = number;
		out->empty = 1;
		return 0;
	}
	at_ch_to_cps(&ch, out);
	return 0;
}

static int at_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_channel ch;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_CHANNELS)
		return -1;
	at_ch_from_cps(in, &ch);
	return at_channel_to_image(&priv->image, &ch);
}

static int at_list_contacts(struct cps_session *s, struct cps_contact *out, size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.ncontacts && (size_t)w < cap; i++) {
		memset(&out[w], 0, sizeof(out[w]));
		out[w].number = cp.contacts[i].index + 1;
		snprintf(out[w].name, sizeof(out[w].name), "%s", cp.contacts[i].name);
		out[w].id = cp.contacts[i].number;
		out[w].type = cp.contacts[i].type;
		w++;
	}
	at_codeplug_free(&cp);
	return w;
}

static int at_put_contact(struct cps_session *s, const struct cps_contact *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	struct at_contact *c = NULL;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_CONTACTS)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.ncontacts; i++) {
		if (cp.contacts[i].index == in->number - 1) {
			c = &cp.contacts[i];
			break;
		}
	}
	if (!c) {
		struct at_contact *nc =
			realloc(cp.contacts, (cp.ncontacts + 1) * sizeof(*nc));
		if (!nc) {
			at_codeplug_free(&cp);
			return -1;
		}
		cp.contacts = nc;
		c = &cp.contacts[cp.ncontacts++];
		memset(c, 0, sizeof(*c));
		c->index = in->number - 1;
	}
	at_copy_name(c->name, sizeof(c->name), in->name);
	c->number = in->id;
	c->type = (uint8_t)(in->type < 0 ? 0 : (in->type > 2 ? 2 : in->type));
	if (at_codeplug_to_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	at_codeplug_free(&cp);
	return 0;
}

static void at_zone_to_cps(const struct at_zone *z, struct cps_zone *out)
{
	int n;

	memset(out, 0, sizeof(*out));
	out->number = z->index + 1;
	snprintf(out->name, sizeof(out->name), "%s", z->name);
	n = z->nchannels;
	if (n > CPS_MAX_ZONE_CHANNELS)
		n = CPS_MAX_ZONE_CHANNELS;
	if (n > AT_ZONE_CHANS)
		n = AT_ZONE_CHANS;
	out->nchannels = n;
	for (int j = 0; j < n; j++)
		out->channels[j] = z->channels[j] + 1; /* 0-based → 1-based */
	out->channel_a = z->channel_a >= 0 ? z->channel_a + 1 : 0;
	out->channel_b = z->channel_b >= 0 ? z->channel_b + 1 : 0;
}

static int at_list_zones(struct cps_session *s, struct cps_zone *out, size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nzones && (size_t)w < cap; i++) {
		at_zone_to_cps(&cp.zones[i], &out[w]);
		w++;
	}
	at_codeplug_free(&cp);
	return w;
}

static int at_get_zone(struct cps_session *s, int number, struct cps_zone *out)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;

	if (!priv || !priv->have_image || !out || number < 1 || number > AT_MAX_ZONES)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nzones; i++) {
		if (cp.zones[i].index == number - 1) {
			at_zone_to_cps(&cp.zones[i], out);
			at_codeplug_free(&cp);
			return 0;
		}
	}
	at_codeplug_free(&cp);
	return -1;
}

static int at_put_zone(struct cps_session *s, const struct cps_zone *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	struct at_zone *z = NULL;
	int n;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_ZONES)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nzones; i++) {
		if (cp.zones[i].index == in->number - 1) {
			z = &cp.zones[i];
			break;
		}
	}
	if (!z) {
		struct at_zone *nz = realloc(cp.zones, (cp.nzones + 1) * sizeof(*nz));
		if (!nz) {
			at_codeplug_free(&cp);
			return -1;
		}
		cp.zones = nz;
		z = &cp.zones[cp.nzones++];
		memset(z, 0, sizeof(*z));
		z->index = in->number - 1;
		z->channel_a = -1;
		z->channel_b = -1;
	}
	at_copy_name(z->name, sizeof(z->name), in->name);
	n = in->nchannels;
	if (n < 0)
		n = 0;
	if (n > AT_ZONE_CHANS)
		n = AT_ZONE_CHANS;
	if (n > CPS_MAX_ZONE_CHANNELS)
		n = CPS_MAX_ZONE_CHANNELS;
	z->nchannels = 0;
	memset(z->channels, 0, sizeof(z->channels));
	for (int j = 0; j < n; j++) {
		int ch = in->channels[j];
		if (ch < 1)
			continue;
		z->channels[z->nchannels++] = ch - 1; /* 1-based → 0-based */
	}
	z->channel_a = in->channel_a >= 1 ? in->channel_a - 1 : -1;
	z->channel_b = in->channel_b >= 1 ? in->channel_b - 1 : -1;
	if (at_codeplug_to_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	at_codeplug_free(&cp);
	return 0;
}

static int at_list_radio_ids(struct cps_session *s, struct cps_radio_id *out,
			     size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nradio_ids && (size_t)w < cap; i++) {
		/* Skip empty/erased slots that somehow still have a bitmap bit. */
		if (cp.radio_ids[i].number == 0 && cp.radio_ids[i].name[0] == '\0')
			continue;
		memset(&out[w], 0, sizeof(out[w]));
		out[w].number = cp.radio_ids[i].index + 1;
		snprintf(out[w].name, sizeof(out[w].name), "%s",
			 cp.radio_ids[i].name);
		out[w].id = cp.radio_ids[i].number;
		w++;
	}
	at_codeplug_free(&cp);
	return w;
}

static int at_put_radio_id(struct cps_session *s, const struct cps_radio_id *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	struct at_radio_id *r = NULL;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_RADIO_IDS)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nradio_ids; i++) {
		if (cp.radio_ids[i].index == in->number - 1) {
			r = &cp.radio_ids[i];
			break;
		}
	}
	if (!r) {
		struct at_radio_id *nr =
			realloc(cp.radio_ids, (cp.nradio_ids + 1) * sizeof(*nr));
		if (!nr) {
			at_codeplug_free(&cp);
			return -1;
		}
		cp.radio_ids = nr;
		r = &cp.radio_ids[cp.nradio_ids++];
		memset(r, 0, sizeof(*r));
		r->index = in->number - 1;
	}
	at_copy_name(r->name, sizeof(r->name), in->name);
	r->number = in->id;
	if (at_codeplug_to_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	at_codeplug_free(&cp);
	return 0;
}

static void at_scan_to_cps(const struct at_scan_list *sl, struct cps_scan_list *out)
{
	int n;

	memset(out, 0, sizeof(*out));
	out->number = sl->index + 1;
	snprintf(out->name, sizeof(out->name), "%s", sl->name);
	n = sl->nmembers;
	if (n > CPS_MAX_SCAN_MEMBERS)
		n = CPS_MAX_SCAN_MEMBERS;
	if (n > AT_SCAN_MEMBERS)
		n = AT_SCAN_MEMBERS;
	out->nmembers = n;
	for (int j = 0; j < n; j++)
		out->members[j] = sl->members[j] + 1;
}

static int at_list_scan_lists(struct cps_session *s, struct cps_scan_list *out,
			      size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nscan_lists && (size_t)w < cap; i++) {
		at_scan_to_cps(&cp.scan_lists[i], &out[w]);
		w++;
	}
	at_codeplug_free(&cp);
	return w;
}

static int at_put_scan_list(struct cps_session *s, const struct cps_scan_list *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	struct at_scan_list *sl = NULL;
	int n;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_SCANLISTS)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nscan_lists; i++) {
		if (cp.scan_lists[i].index == in->number - 1) {
			sl = &cp.scan_lists[i];
			break;
		}
	}
	if (!sl) {
		struct at_scan_list *ns =
			realloc(cp.scan_lists, (cp.nscan_lists + 1) * sizeof(*ns));
		if (!ns) {
			at_codeplug_free(&cp);
			return -1;
		}
		cp.scan_lists = ns;
		sl = &cp.scan_lists[cp.nscan_lists++];
		memset(sl, 0, sizeof(*sl));
		sl->index = in->number - 1;
	}
	at_copy_name(sl->name, sizeof(sl->name), in->name);
	n = in->nmembers;
	if (n < 0)
		n = 0;
	if (n > AT_SCAN_MEMBERS)
		n = AT_SCAN_MEMBERS;
	if (n > CPS_MAX_SCAN_MEMBERS)
		n = CPS_MAX_SCAN_MEMBERS;
	sl->nmembers = 0;
	memset(sl->members, 0, sizeof(sl->members));
	for (int j = 0; j < n; j++) {
		int ch = in->members[j];
		if (ch < 1)
			continue;
		sl->members[sl->nmembers++] = ch - 1;
	}
	if (at_codeplug_to_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	at_codeplug_free(&cp);
	return 0;
}

static void at_rxg_to_cps(const struct at_rx_group *g, struct cps_rx_group *out)
{
	int n;

	memset(out, 0, sizeof(*out));
	out->number = g->index + 1;
	snprintf(out->name, sizeof(out->name), "%s", g->name);
	n = g->nmembers;
	if (n > CPS_MAX_RXG_MEMBERS)
		n = CPS_MAX_RXG_MEMBERS;
	if (n > AT_RXG_MEMBERS)
		n = AT_RXG_MEMBERS;
	out->nmembers = n;
	for (int j = 0; j < n; j++)
		out->members[j] = g->members[j] + 1;
}

static int at_list_rx_groups(struct cps_session *s, struct cps_rx_group *out,
			     size_t cap)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nrx_groups && (size_t)w < cap; i++) {
		at_rxg_to_cps(&cp.rx_groups[i], &out[w]);
		w++;
	}
	at_codeplug_free(&cp);
	return w;
}

static int at_put_rx_group(struct cps_session *s, const struct cps_rx_group *in)
{
	struct at_priv *priv = at_priv(s);
	struct at_codeplug cp;
	struct at_rx_group *g = NULL;
	int n;

	if (!priv || !priv->have_image || !in || in->number < 1 ||
	    in->number > AT_MAX_RXGROUPS)
		return -1;
	at_codeplug_init(&cp);
	if (at_codeplug_from_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	for (int i = 0; i < cp.nrx_groups; i++) {
		if (cp.rx_groups[i].index == in->number - 1) {
			g = &cp.rx_groups[i];
			break;
		}
	}
	if (!g) {
		struct at_rx_group *ng =
			realloc(cp.rx_groups, (cp.nrx_groups + 1) * sizeof(*ng));
		if (!ng) {
			at_codeplug_free(&cp);
			return -1;
		}
		cp.rx_groups = ng;
		g = &cp.rx_groups[cp.nrx_groups++];
		memset(g, 0, sizeof(*g));
		g->index = in->number - 1;
	}
	at_copy_name(g->name, sizeof(g->name), in->name);
	n = in->nmembers;
	if (n < 0)
		n = 0;
	if (n > AT_RXG_MEMBERS)
		n = AT_RXG_MEMBERS;
	if (n > CPS_MAX_RXG_MEMBERS)
		n = CPS_MAX_RXG_MEMBERS;
	g->nmembers = 0;
	memset(g->members, 0, sizeof(g->members));
	for (int j = 0; j < n; j++) {
		int c = in->members[j];
		if (c < 1)
			continue;
		g->members[g->nmembers++] = c - 1;
	}
	if (at_codeplug_to_image(&cp, &priv->image) != 0) {
		at_codeplug_free(&cp);
		return -1;
	}
	at_codeplug_free(&cp);
	return 0;
}

static int at_schema_file_readable(char *out, size_t out_sz, const char *dir,
				   const char *name)
{
	if (!dir || !dir[0] || !name)
		return -1;
	snprintf(out, out_sz, "%s/%s", dir, name);
	return access(out, R_OK) == 0 ? 0 : -1;
}

static void at_exe_dir(char *out, size_t out_sz)
{
	char link[512];
	ssize_t n;
	char *slash;

	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	n = readlink("/proc/self/exe", link, sizeof(link) - 1);
	if (n < 0)
		return;
	link[n] = '\0';
	slash = strrchr(link, '/');
	if (!slash)
		return;
	*slash = '\0';
	snprintf(out, out_sz, "%s", link);
}

static int at_schema_path_for(const struct at_schema_id *id, char *out, size_t out_sz)
{
	const char *env = getenv("CODEPLUG_STUDIO_SCHEMA");
	char exe[512];
	char near_exe[640];

	if (env && env[0] && at_schema_file_readable(out, out_sz, env, id->json_name) == 0)
		return 0;

	at_exe_dir(exe, sizeof(exe));
	if (exe[0]) {
		/* Installed layout: $prefix/bin/codeplug-studio → ../share/.../schema/anytone */
		snprintf(near_exe, sizeof(near_exe),
			 "%s/../share/codeplug-studio/schema/anytone", exe);
		if (at_schema_file_readable(out, out_sz, near_exe, id->json_name) == 0)
			return 0;
		/* Running from the build tree (binary in repo root). */
		snprintf(near_exe, sizeof(near_exe), "%s/backends/anytone/schema", exe);
		if (at_schema_file_readable(out, out_sz, near_exe, id->json_name) == 0)
			return 0;
	}

	if (at_schema_file_readable(out, out_sz, "backends/anytone/schema",
				    id->json_name) == 0)
		return 0;
	if (at_schema_file_readable(out, out_sz,
				    "/usr/local/share/codeplug-studio/schema/anytone",
				    id->json_name) == 0)
		return 0;
	if (at_schema_file_readable(out, out_sz,
				    "/usr/share/codeplug-studio/schema/anytone",
				    id->json_name) == 0)
		return 0;
	return -1;
}

static struct at_schema *at_ensure_schema(struct at_priv *priv)
{
	char model[16];
	const struct at_schema_id *id;
	char path[768];

	if (!priv || !priv->have_image)
		return NULL;
	if (priv->schema)
		return priv->schema;

	memset(model, 0, sizeof(model));
	memcpy(model, priv->image.model, sizeof(priv->image.model));
	if (!model[0] && priv->radio_model[0])
		snprintf(model, sizeof(model), "%s", priv->radio_model);
	id = at_schema_lookup(model);
	if (!id)
		return NULL;
	if (at_schema_path_for(id, path, sizeof(path)) != 0)
		return NULL;
	priv->schema = at_schema_load_file(path);
	return priv->schema;
}

static int at_get_optional_json(struct cps_session *s, char **json_out)
{
	struct at_priv *priv = at_priv(s);
	struct at_schema *sch;
	cJSON *opt;
	char *printed;

	if (!priv || !priv->have_image || !json_out)
		return -1;
	*json_out = NULL;
	sch = at_ensure_schema(priv);
	if (!sch)
		return -1;
	opt = at_schema_decode_optional(sch, &priv->image);
	if (!opt)
		return -1;
	printed = cJSON_PrintUnformatted(opt);
	cJSON_Delete(opt);
	if (!printed)
		return -1;
	*json_out = printed;
	return 0;
}

static int at_put_optional_json(struct cps_session *s, const char *json)
{
	struct at_priv *priv = at_priv(s);
	struct at_schema *sch;
	cJSON *opt;

	if (!priv || !priv->have_image || !json)
		return -1;
	sch = at_ensure_schema(priv);
	if (!sch)
		return -1;
	opt = cJSON_Parse(json);
	if (!opt || !cJSON_IsObject(opt)) {
		cJSON_Delete(opt);
		return -1;
	}
	if (at_schema_encode_optional(sch, &priv->image, opt) != 0) {
		cJSON_Delete(opt);
		return -1;
	}
	cJSON_Delete(opt);
	return 0;
}

const struct cps_backend cps_backend_anytone = {
	.id = "anytone",
	.display_name = "Anytone / BTECH (D878UV, D578UV/Plus, DMR-6X2UV)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_CHANNELS_DMR |
			CPS_CAP_CONTACTS | CPS_CAP_ZONES | CPS_CAP_SCAN_LISTS |
			CPS_CAP_RADIO_IDS | CPS_CAP_RX_GROUPS | CPS_CAP_APRS |
			CPS_CAP_CALLSIGN_DB,
	.probe = at_probe,
	.open = at_open,
	.close = at_close,
	.connect = at_connect,
	.identify = at_identify_session,
	.read_all = at_read_all,
	.write_all = at_write_all,
	.read_parts = at_read_parts,
	.write_parts = at_write_parts,
	.import_file = at_import_file,
	.export_file = at_export_file,
	.write_allowed = at_write_allowed,
	.list_channels = at_list_channels,
	.get_channel = at_get_channel,
	.put_channel = at_put_channel,
	.list_contacts = at_list_contacts,
	.put_contact = at_put_contact,
	.list_zones = at_list_zones,
	.get_zone = at_get_zone,
	.put_zone = at_put_zone,
	.list_radio_ids = at_list_radio_ids,
	.put_radio_id = at_put_radio_id,
	.list_scan_lists = at_list_scan_lists,
	.put_scan_list = at_put_scan_list,
	.list_rx_groups = at_list_rx_groups,
	.put_rx_group = at_put_rx_group,
	.get_optional_json = at_get_optional_json,
	.put_optional_json = at_put_optional_json,
	.write_callsign_db = at_write_callsign_db,
};
