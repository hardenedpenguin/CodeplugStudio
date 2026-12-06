#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_util.h"

#include "codeplug.h"
#include "eeprom.h"
#include "json_io.h"
#include "protocol.h"
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const struct cps_backend cps_backend_nicfw;

struct nf_priv {
	struct nf_image image;
	int have_image;
};

/* TIDRADIO TD-H3 / nicFW USB-serial adapters. */
static const struct cps_usb_id nf_ids[] = {
	{ 0x1a86, 0x7523 }, /* CH340 */
	{ 0x1a86, 0x5523 }, /* CH341 */
	{ 0x10c4, 0xea60 }, /* CP210x */
	{ 0x0403, 0x6001 }, /* FT232 */
};

static struct nf_priv *nf_priv(struct cps_session *s)
{
	return s ? (struct nf_priv *)s->priv : NULL;
}

static int path_is_json(const char *path)
{
	size_t n;
	if (!path)
		return 0;
	n = strlen(path);
	return n >= 5 && strcasecmp(path + n - 5, ".json") == 0;
}

static int nf_probe(char *dev_out, size_t dev_out_sz)
{
	char *found[8];
	int n = cps_serial_detect(found, 8, nf_ids, sizeof(nf_ids) / sizeof(nf_ids[0]));
	if (n <= 0)
		return -1;
	snprintf(dev_out, dev_out_sz, "%s", found[0]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

static int nf_open(struct cps_session **out, const char *device)
{
	char path[128];
	int offline = 0;
	int fd = -1;

	if (device && strcmp(device, "-") == 0)
		offline = 1;

	if (!offline) {
		if (!device || !device[0]) {
			if (nf_probe(path, sizeof(path)) != 0)
				return -1;
			device = path;
		}
		fd = cps_serial_open(device, 38400);
		if (fd < 0)
			return -1;
	}

	struct cps_session *s = calloc(1, sizeof(*s));
	struct nf_priv *priv = calloc(1, sizeof(*priv));
	if (!s || !priv) {
		free(s);
		free(priv);
		if (fd >= 0)
			cps_serial_close(fd);
		return -1;
	}

	nf_image_init(&priv->image);
	s->backend = &cps_backend_nicfw;
	s->fd = fd;
	s->priv = priv;
	*out = s;
	return 0;
}

static void nf_close(struct cps_session *s)
{
	if (!s)
		return;
	if (s->fd >= 0)
		cps_serial_close(s->fd);
	free(s->priv);
	free(s);
}

static int nf_connect(struct cps_session *s, const char *device)
{
	char path[128];

	if (!s)
		return -1;
	if (!device || !device[0]) {
		if (nf_probe(path, sizeof(path)) != 0)
			return -1;
		device = path;
	}
	if (s->fd >= 0) {
		cps_serial_close(s->fd);
		s->fd = -1;
	}
	s->fd = cps_serial_open(device, 38400);
	return s->fd < 0 ? -1 : 0;
}

static void nf_ch_to_cps(const struct nf_channel *in, struct cps_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->number = in->number;
	snprintf(out->name, sizeof(out->name), "%s", in->name);
	out->rx_hz = in->rx_hz;
	out->tx_hz = in->tx_hz;
	out->rx_tone = in->rx_tone;
	out->tx_tone = in->tx_tone;
	out->tx_power = in->tx_power;
	out->modulation = in->modulation;
	out->bandwidth = in->bandwidth;
	snprintf(out->groups, sizeof(out->groups), "%s", in->groups);
	out->empty = in->empty;
}

static void nf_ch_from_cps(const struct cps_channel *in, struct nf_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->number = in->number;
	memcpy(out->name, in->name, sizeof(out->name) - 1);
	out->name[sizeof(out->name) - 1] = '\0';
	out->rx_hz = in->rx_hz;
	out->tx_hz = in->tx_hz;
	out->rx_tone = in->rx_tone;
	out->tx_tone = in->tx_tone;
	out->tx_power = in->tx_power;
	out->modulation = in->modulation;
	out->bandwidth = in->bandwidth;
	memcpy(out->groups, in->groups, sizeof(out->groups) - 1);
	out->groups[sizeof(out->groups) - 1] = '\0';
	out->empty = in->empty;
	out->flags_raw = (uint8_t)(0xf8 | ((in->modulation & 3) << 1) | (in->bandwidth & 1));
}

static int nf_list_channels(struct cps_session *s, struct cps_channel *out, size_t cap)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_channel list[NF_NUM_CHANNELS];
	int n, i, w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	n = nf_codeplug_list_channels(&priv->image, list, NF_NUM_CHANNELS);
	if (n < 0)
		return -1;
	for (i = 0; i < n && (size_t)w < cap; i++)
		nf_ch_to_cps(&list[i], &out[w++]);
	return w;
}

static int nf_get_channel(struct cps_session *s, int number, struct cps_channel *out)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_channel ch;

	if (!priv || !priv->have_image || !out)
		return -1;
	if (nf_channel_from_image(&priv->image, number, &ch) != 0)
		return -1;
	nf_ch_to_cps(&ch, out);
	return 0;
}

static int nf_put_channel(struct cps_session *s, const struct cps_channel *in)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_channel ch, cur;

	if (!priv || !priv->have_image || !in)
		return -1;
	if (in->number < 1 || in->number > NF_NUM_CHANNELS)
		return -1;

	nf_ch_from_cps(in, &ch);
	if (nf_channel_from_image(&priv->image, in->number, &cur) == 0 && !cur.empty) {
		ch.flags_raw = (uint8_t)((cur.flags_raw & 0xf8) |
					 ((in->modulation & 3) << 1) |
					 (in->bandwidth & 1));
	}
	return nf_channel_to_image(&priv->image, &ch);
}

static void nf_fill_identity(struct nf_priv *priv, struct cps_identity *id)
{
	memset(id, 0, sizeof(*id));
	snprintf(id->vendor, sizeof(id->vendor), "TIDRADIO");
	snprintf(id->model, sizeof(id->model), "TD-H3 (nicFW)");
	snprintf(id->backend_id, sizeof(id->backend_id), "nicfw");
	if (priv && priv->have_image) {
		snprintf(id->firmware, sizeof(id->firmware), "%s",
			 priv->image.endian == NF_ENDIAN_BIG ? "V2.5.x" : "V2.0.x");
	} else {
		snprintf(id->firmware, sizeof(id->firmware), "%s", "");
	}
}

static int nf_identify(struct cps_session *s, struct cps_identity *id)
{
	struct nf_priv *priv = nf_priv(s);
	if (!s || !id)
		return -1;

	if (s->fd >= 0) {
		cps_serial_flush(s->fd);
		if (nf_ping(s->fd) != 0) {
			(void)nf_radio_enable(s->fd);
			cps_serial_flush(s->fd);
			if (nf_ping(s->fd) != 0)
				return -1;
		}
	}

	nf_fill_identity(priv, id);
	return 0;
}

struct nf_progress_ctx {
	cps_progress_fn cb;
	void *ud;
};

static void nf_progress_adapt(unsigned block, unsigned total, void *ctx)
{
	struct nf_progress_ctx *p = ctx;
	if (p && p->cb)
		p->cb(block, total, "EEPROM", p->ud);
}

static int nf_read_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_progress_ctx pctx = { .cb = cb, .ud = ud };

	if (!s || !priv || s->fd < 0)
		return -1;

	nf_image_init(&priv->image);
	if (nf_eeprom_read_all(s->fd, priv->image.data, sizeof(priv->image.data),
			       nf_progress_adapt, &pctx) != 0)
		return -1;

	priv->image.endian =
		nf_image_guess_endian(priv->image.data, sizeof(priv->image.data));
	priv->have_image = 1;
	return 0;
}

static int nf_write_allowed(struct cps_session *s, char *err, size_t err_sz)
{
	struct nf_priv *priv = nf_priv(s);
	char desc[192];

	if (!priv || !priv->have_image) {
		if (err && err_sz)
			snprintf(err, err_sz, "no codeplug image loaded");
		return -1;
	}

	if (nf_image_power_tables_documented(&priv->image))
		return 0;

	nf_image_power_tables_describe(&priv->image, desc, sizeof(desc));
	if (err && err_sz) {
		snprintf(err, err_sz,
			 "%s — refuse write (use --force if this radio truly has blank PA tables)",
			 desc);
	}
	return -1;
}

static int nf_write_all(struct cps_session *s, cps_progress_fn cb, void *ud)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_progress_ctx pctx = { .cb = cb, .ud = ud };

	if (!s || !priv || !priv->have_image || s->fd < 0)
		return -1;

	return nf_eeprom_write_all(s->fd, priv->image.data, sizeof(priv->image.data),
				   nf_progress_adapt, &pctx);
}

static int nf_import_json(struct nf_priv *priv, const char *path,
			  const struct nf_image *base)
{
	size_t got = 0;
	char *json = NULL;
	FILE *f = fopen(path, "rb");
	const char *warn = NULL;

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

	if (nf_codeplug_from_json(&priv->image, json, base, &warn) != 0) {
		free(json);
		return -1;
	}
	free(json);
	(void)warn;
	priv->have_image = 1;
	return 0;
}

static int nf_import_file(struct cps_session *s, const char *path)
{
	struct nf_priv *priv = nf_priv(s);
	if (!priv || !path)
		return -1;

	if (path_is_json(path))
		return nf_import_json(priv, path, NULL);

	nf_image_init(&priv->image);
	if (nf_image_load(&priv->image, path) != 0)
		return -1;
	priv->have_image = 1;
	return 0;
}

static int nf_export_file(struct cps_session *s, const char *path)
{
	struct nf_priv *priv = nf_priv(s);
	if (!priv || !priv->have_image || !path)
		return -1;

	if (path_is_json(path)) {
		char *json = nf_codeplug_to_json(&priv->image);
		int rc;
		if (!json)
			return -1;
		rc = cps_write_file(path, json, strlen(json));
		free(json);
		return rc;
	}

	return nf_image_save(&priv->image, path);
}

static int nf_get_settings(struct cps_session *s, struct cps_settings *out)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_settings ns;

	if (!priv || !priv->have_image || !out)
		return -1;
	if (nf_settings_from_image(&priv->image, &ns) != 0)
		return -1;
	memset(out, 0, sizeof(*out));
	out->squelch = ns.squelch;
	out->dual_watch = ns.dual_watch;
	out->active_vfo = ns.active_vfo;
	out->step_hz = ns.step;
	out->mic_gain = ns.mic_gain;
	out->lcd_brightness = ns.lcd_brightness;
	out->lcd_timeout = ns.lcd_timeout;
	out->vox = ns.vox;
	out->vox_tail = ns.vox_tail;
	out->tx_timeout = ns.tx_timeout;
	out->key_tones = ns.key_tones;
	out->power_save = ns.power_save;
	out->bluetooth = ns.bluetooth;
	out->key_lock = ns.key_lock;
	out->rf_gain = ns.rf_gain;
	out->ste = ns.ste;
	out->scan_resume = ns.scan_resume;
	out->tone_monitor = ns.tone_monitor;
	out->repeater_tone = ns.repeater_tone;
	out->ptt_mode = ns.ptt_mode;
	out->batt_style = ns.batt_style;
	out->sbar_style = ns.sbar_style;
	out->af_filters = ns.af_filters;
	out->dimmer = ns.dimmer;
	out->noise_gate = ns.noise_gate;
	out->auto_floor = ns.auto_floor;
	out->lcd_inverted = ns.lcd_inverted;
	out->pin_action = ns.pin_action;
	out->dual_watch_delay = ns.dual_watch_delay;
	out->sbar_always_on = ns.sbar_always_on;
	out->tx_mod_meter = ns.tx_mod_meter;
	out->breathe = ns.breathe;
	out->rx_split = ns.rx_split;
	out->tx_split = ns.tx_split;
	out->tx_deviation = ns.tx_deviation;
	out->scan_range = ns.scan_range;
	out->scan_persist = ns.scan_persist;
	out->ultra_scan = ns.ultra_scan;
	out->gamma = ns.gamma;
	out->pin = ns.pin;
	out->scan_update = ns.scan_update;
	{
		char labels[NF_NUM_GROUP_LABELS][NF_GROUP_LABEL_LEN];
		if (nf_group_labels_from_image(&priv->image, labels) == 0) {
			for (int i = 0; i < CPS_NF_GROUP_LABELS && i < NF_NUM_GROUP_LABELS; i++) {
				memcpy(out->group_label[i], labels[i],
				       sizeof(out->group_label[i]) - 1);
				out->group_label[i][sizeof(out->group_label[i]) - 1] = '\0';
			}
			out->have_group_labels = 1;
		}
	}
	for (int v = 0; v < 2; v++) {
		out->vfo_state[v].group = ns.vfo_state[v].group;
		out->vfo_state[v].last_group = ns.vfo_state[v].last_group;
		out->vfo_state[v].mode = ns.vfo_state[v].mode;
		memcpy(out->vfo_state[v].group_mode_channels,
		       ns.vfo_state[v].group_mode_channels, 16);
	}
	out->have_vfo_state = 1;
	out->dtmf_dev = ns.dtmf_dev;
	out->dtmf_speed = ns.dtmf_speed;
	out->asl = ns.asl;
	out->disable_fmt = ns.disable_fmt;
	out->if_freq = ns.if_freq;
	out->locked_vfo = ns.locked_vfo;
	out->sub_tone_deviation = ns.sub_tone_deviation;
	out->sq_noise_lev = ns.sq_noise_lev;
	{
		struct nf_calibration cal;
		if (nf_calibration_from_image(&priv->image, &cal) == 0) {
			out->cal_xtal671 = cal.xtal671;
			out->cal_max_power_watts_uhf = cal.max_power_watts_uhf;
			out->cal_max_power_setting_uhf = cal.max_power_setting_uhf;
			out->cal_max_power_watts_vhf = cal.max_power_watts_vhf;
			out->cal_max_power_setting_vhf = cal.max_power_setting_vhf;
			out->have_calibration = 1;
		}
	}
	return 0;
}

static int nf_put_settings(struct cps_session *s, const struct cps_settings *in)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_settings ns;

	if (!priv || !priv->have_image || !in)
		return -1;
	if (nf_settings_from_image(&priv->image, &ns) != 0)
		return -1;
	ns.squelch = in->squelch;
	ns.dual_watch = in->dual_watch;
	ns.active_vfo = in->active_vfo;
	ns.step = in->step_hz;
	ns.mic_gain = in->mic_gain;
	ns.lcd_brightness = in->lcd_brightness;
	ns.lcd_timeout = in->lcd_timeout;
	ns.vox = in->vox;
	ns.vox_tail = in->vox_tail;
	ns.tx_timeout = in->tx_timeout;
	ns.key_tones = in->key_tones;
	ns.power_save = in->power_save;
	ns.bluetooth = in->bluetooth;
	ns.key_lock = in->key_lock;
	ns.rf_gain = in->rf_gain;
	ns.ste = in->ste;
	ns.scan_resume = in->scan_resume;
	ns.tone_monitor = in->tone_monitor;
	ns.repeater_tone = in->repeater_tone;
	ns.ptt_mode = in->ptt_mode;
	ns.batt_style = in->batt_style;
	ns.sbar_style = in->sbar_style;
	ns.af_filters = in->af_filters;
	ns.dimmer = in->dimmer;
	ns.noise_gate = in->noise_gate;
	ns.auto_floor = in->auto_floor;
	ns.lcd_inverted = in->lcd_inverted;
	ns.pin_action = in->pin_action;
	ns.dual_watch_delay = in->dual_watch_delay;
	ns.sbar_always_on = in->sbar_always_on;
	ns.tx_mod_meter = in->tx_mod_meter;
	ns.breathe = in->breathe;
	ns.rx_split = in->rx_split;
	ns.tx_split = in->tx_split;
	ns.tx_deviation = in->tx_deviation;
	ns.scan_range = in->scan_range;
	ns.scan_persist = in->scan_persist;
	ns.ultra_scan = in->ultra_scan;
	ns.gamma = in->gamma;
	ns.pin = in->pin;
	ns.scan_update = in->scan_update;
	ns.dtmf_dev = in->dtmf_dev;
	ns.dtmf_speed = in->dtmf_speed;
	ns.asl = in->asl;
	ns.disable_fmt = in->disable_fmt;
	ns.if_freq = in->if_freq;
	ns.locked_vfo = in->locked_vfo;
	ns.sub_tone_deviation = in->sub_tone_deviation;
	ns.sq_noise_lev = in->sq_noise_lev;
	if (in->have_vfo_state) {
		for (int v = 0; v < 2; v++) {
			ns.vfo_state[v].group = in->vfo_state[v].group;
			ns.vfo_state[v].last_group = in->vfo_state[v].last_group;
			ns.vfo_state[v].mode = in->vfo_state[v].mode;
			memcpy(ns.vfo_state[v].group_mode_channels,
			       in->vfo_state[v].group_mode_channels, 16);
		}
	}
	if (!ns.magic)
		ns.magic = NF_SETTINGS_MAGIC;
	if (nf_settings_to_image(&priv->image, &ns) != 0)
		return -1;
	if (in->have_group_labels) {
		char labels[NF_NUM_GROUP_LABELS][NF_GROUP_LABEL_LEN];
		memset(labels, 0, sizeof(labels));
		for (int i = 0; i < CPS_NF_GROUP_LABELS && i < NF_NUM_GROUP_LABELS; i++)
			snprintf(labels[i], sizeof(labels[i]), "%s", in->group_label[i]);
		if (nf_group_labels_to_image(&priv->image, labels) != 0)
			return -1;
	}
	if (in->have_calibration) {
		struct nf_calibration cal;
		cal.xtal671 = in->cal_xtal671;
		cal.max_power_watts_uhf = in->cal_max_power_watts_uhf;
		cal.max_power_setting_uhf = in->cal_max_power_setting_uhf;
		cal.max_power_watts_vhf = in->cal_max_power_watts_vhf;
		cal.max_power_setting_vhf = in->cal_max_power_setting_vhf;
		if (nf_calibration_to_image(&priv->image, &cal) != 0)
			return -1;
	}
	return 0;
}

static int nf_list_band_plans(struct cps_session *s, struct cps_band_plan *out,
			      size_t cap)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_band_plan plans[NF_NUM_BAND_PLANS];
	size_t n = NF_NUM_BAND_PLANS;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	if (nf_band_plans_from_image(&priv->image, plans) != 0)
		return -1;
	if (cap < n)
		n = cap;
	for (size_t i = 0; i < n; i++) {
		memset(&out[w], 0, sizeof(out[w]));
		out[w].index = (int)i;
		out[w].start_hz = plans[i].start_hz;
		out[w].end_hz = plans[i].end_hz;
		out[w].max_power = plans[i].max_power;
		out[w].tx_allowed = plans[i].tx_allowed;
		out[w].wrap = plans[i].wrap;
		out[w].modulation = plans[i].modulation;
		out[w].bandwidth = plans[i].bandwidth;
		out[w].empty = plans[i].empty;
		w++;
	}
	return w;
}

static int nf_put_band_plan(struct cps_session *s, const struct cps_band_plan *in)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_band_plan plans[NF_NUM_BAND_PLANS];

	if (!priv || !priv->have_image || !in)
		return -1;
	if (in->index < 0 || in->index >= NF_NUM_BAND_PLANS)
		return -1;
	if (nf_band_plans_from_image(&priv->image, plans) != 0)
		return -1;
	plans[in->index].start_hz = in->start_hz;
	plans[in->index].end_hz = in->end_hz;
	plans[in->index].max_power = in->max_power;
	plans[in->index].tx_allowed = in->tx_allowed;
	plans[in->index].wrap = in->wrap;
	plans[in->index].modulation = in->modulation;
	plans[in->index].bandwidth = in->bandwidth;
	plans[in->index].empty = in->empty || (in->start_hz == 0 && in->end_hz == 0);
	return nf_band_plans_to_image(&priv->image, plans);
}

static int nf_list_scan_presets(struct cps_session *s, struct cps_scan_preset *out,
				size_t cap)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_scan_preset presets[NF_NUM_SCAN_PRESETS];
	size_t n = NF_NUM_SCAN_PRESETS;
	int w = 0;

	if (!priv || !priv->have_image || !out || cap == 0)
		return -1;
	if (nf_scan_presets_from_image(&priv->image, presets) != 0)
		return -1;
	if (cap < n)
		n = cap;
	for (size_t i = 0; i < n; i++) {
		memset(&out[w], 0, sizeof(out[w]));
		out[w].index = (int)i;
		out[w].start_hz = presets[i].start_hz;
		out[w].range_10khz = presets[i].range_10khz;
		out[w].step_hz = presets[i].step_hz;
		out[w].resume = presets[i].resume;
		out[w].persist = presets[i].persist;
		out[w].modulation = presets[i].modulation;
		out[w].ultrascan = presets[i].ultrascan;
		snprintf(out[w].label, sizeof(out[w].label), "%s", presets[i].label);
		out[w].empty = presets[i].empty;
		w++;
	}
	return w;
}

static int nf_put_scan_preset(struct cps_session *s, const struct cps_scan_preset *in)
{
	struct nf_priv *priv = nf_priv(s);
	struct nf_scan_preset presets[NF_NUM_SCAN_PRESETS];

	if (!priv || !priv->have_image || !in)
		return -1;
	if (in->index < 0 || in->index >= NF_NUM_SCAN_PRESETS)
		return -1;
	if (nf_scan_presets_from_image(&priv->image, presets) != 0)
		return -1;
	presets[in->index].start_hz = in->start_hz;
	presets[in->index].range_10khz = in->range_10khz;
	presets[in->index].step_hz = in->step_hz;
	presets[in->index].resume = in->resume;
	presets[in->index].persist = in->persist;
	presets[in->index].modulation = in->modulation;
	presets[in->index].ultrascan = in->ultrascan;
	snprintf(presets[in->index].label, sizeof(presets[in->index].label), "%s",
		 in->label);
	presets[in->index].empty = in->empty || in->start_hz == 0;
	return nf_scan_presets_to_image(&priv->image, presets);
}

const struct cps_backend cps_backend_nicfw = {
	.id = "nicfw",
	.display_name = "TIDRADIO TD-H3 (nicFW)",
	.capabilities = CPS_CAP_CHANNELS_ANALOG | CPS_CAP_SETTINGS |
			CPS_CAP_BAND_PLANS | CPS_CAP_POWER_TABLES,
	.probe = nf_probe,
	.open = nf_open,
	.close = nf_close,
	.connect = nf_connect,
	.identify = nf_identify,
	.read_all = nf_read_all,
	.write_all = nf_write_all,
	.import_file = nf_import_file,
	.export_file = nf_export_file,
	.write_allowed = nf_write_allowed,
	.list_channels = nf_list_channels,
	.get_channel = nf_get_channel,
	.put_channel = nf_put_channel,
	.get_settings = nf_get_settings,
	.put_settings = nf_put_settings,
	.list_band_plans = nf_list_band_plans,
	.put_band_plan = nf_put_band_plan,
	.list_scan_presets = nf_list_scan_presets,
	.put_scan_preset = nf_put_scan_preset,
};
