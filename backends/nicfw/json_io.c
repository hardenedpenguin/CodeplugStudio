#include "json_io.h"

#include "codeplug.h"
#include "settings.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *bytes_to_hex(const uint8_t *data, size_t len)
{
    static const char *hexd = "0123456789abcdef";
    char *s = malloc(len * 2 + 1);
    if (!s)
        return NULL;
    for (size_t i = 0; i < len; i++) {
        s[i * 2] = hexd[data[i] >> 4];
        s[i * 2 + 1] = hexd[data[i] & 0xf];
    }
    s[len * 2] = '\0';
    return s;
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int hex_to_bytes(const char *hex, uint8_t *out, size_t out_len)
{
    size_t n = strlen(hex);
    if (n != out_len * 2)
        return -1;
    for (size_t i = 0; i < out_len; i++) {
        int hi = hex_nibble(hex[i * 2]);
        int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0)
            return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

static cJSON *channel_to_json(const struct nf_channel *ch)
{
    cJSON *o = cJSON_CreateObject();
    if (!o)
        return NULL;
    cJSON_AddNumberToObject(o, "number", ch->number);
    cJSON_AddStringToObject(o, "name", ch->name);
    cJSON_AddNumberToObject(o, "rx_hz", ch->rx_hz);
    cJSON_AddNumberToObject(o, "tx_hz", ch->tx_hz);
    cJSON_AddNumberToObject(o, "rx_tone", ch->rx_tone);
    cJSON_AddNumberToObject(o, "tx_tone", ch->tx_tone);
    cJSON_AddNumberToObject(o, "tx_power", ch->tx_power);
    cJSON_AddStringToObject(o, "groups", ch->groups);
    cJSON_AddNumberToObject(o, "modulation", ch->modulation);
    cJSON_AddNumberToObject(o, "bandwidth", ch->bandwidth);
    cJSON_AddNumberToObject(o, "flags_raw", ch->flags_raw);
    cJSON_AddBoolToObject(o, "empty", ch->empty);
    return o;
}

static int channel_from_json(cJSON *o, struct nf_channel *ch)
{
    memset(ch, 0, sizeof(*ch));
    cJSON *n = cJSON_GetObjectItemCaseSensitive(o, "number");
    if (!cJSON_IsNumber(n))
        return -1;
    ch->number = (int)n->valuedouble;
    ch->empty = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "empty"));
    if (ch->empty)
        return 0;

    cJSON *s;
    s = cJSON_GetObjectItemCaseSensitive(o, "name");
    if (cJSON_IsString(s) && s->valuestring)
        snprintf(ch->name, sizeof(ch->name), "%s", s->valuestring);

    s = cJSON_GetObjectItemCaseSensitive(o, "rx_hz");
    if (cJSON_IsNumber(s))
        ch->rx_hz = (uint32_t)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "tx_hz");
    if (cJSON_IsNumber(s))
        ch->tx_hz = (uint32_t)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "rx_tone");
    if (cJSON_IsNumber(s))
        ch->rx_tone = (uint16_t)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "tx_tone");
    if (cJSON_IsNumber(s))
        ch->tx_tone = (uint16_t)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "tx_power");
    if (cJSON_IsNumber(s))
        ch->tx_power = (uint8_t)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "groups");
    if (cJSON_IsString(s) && s->valuestring)
        snprintf(ch->groups, sizeof(ch->groups), "%s", s->valuestring);
    s = cJSON_GetObjectItemCaseSensitive(o, "modulation");
    if (cJSON_IsNumber(s))
        ch->modulation = (int)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "bandwidth");
    if (cJSON_IsNumber(s))
        ch->bandwidth = (int)s->valuedouble;
    s = cJSON_GetObjectItemCaseSensitive(o, "flags_raw");
    if (cJSON_IsNumber(s))
        ch->flags_raw = (uint8_t)s->valuedouble;
    else
        ch->flags_raw = (uint8_t)(0xf8 | ((ch->modulation & 3) << 1) | (ch->bandwidth & 1));
    return 0;
}

static cJSON *vfo_state_to_json(const struct nf_vfo_state *vs)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "group", vs->group);
    cJSON_AddNumberToObject(o, "last_group", vs->last_group);
    cJSON_AddNumberToObject(o, "mode", vs->mode);
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < 16; i++)
        cJSON_AddItemToArray(arr, cJSON_CreateNumber(vs->group_mode_channels[i]));
    cJSON_AddItemToObject(o, "group_mode_channels", arr);
    return o;
}

static int vfo_state_from_json(cJSON *o, struct nf_vfo_state *vs)
{
    memset(vs, 0, sizeof(*vs));
    if (!cJSON_IsObject(o))
        return -1;
    cJSON *n;
    n = cJSON_GetObjectItemCaseSensitive(o, "group");
    if (cJSON_IsNumber(n))
        vs->group = (uint8_t)n->valuedouble;
    n = cJSON_GetObjectItemCaseSensitive(o, "last_group");
    if (cJSON_IsNumber(n))
        vs->last_group = (uint8_t)n->valuedouble;
    n = cJSON_GetObjectItemCaseSensitive(o, "mode");
    if (cJSON_IsNumber(n))
        vs->mode = (uint8_t)n->valuedouble;
    cJSON *arr = cJSON_GetObjectItemCaseSensitive(o, "group_mode_channels");
    if (cJSON_IsArray(arr)) {
        int i = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, arr) {
            if (i >= 16)
                break;
            if (cJSON_IsNumber(it))
                vs->group_mode_channels[i] = (uint8_t)it->valuedouble;
            i++;
        }
    }
    return 0;
}

static cJSON *settings_to_json(const struct nf_settings *s)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "magic", s->magic);
    cJSON_AddNumberToObject(o, "squelch", s->squelch);
    cJSON_AddNumberToObject(o, "dual_watch", s->dual_watch);
    cJSON_AddNumberToObject(o, "auto_floor", s->auto_floor);
    cJSON_AddNumberToObject(o, "active_vfo", s->active_vfo);
    cJSON_AddNumberToObject(o, "step", s->step);
    cJSON_AddNumberToObject(o, "rx_split", s->rx_split);
    cJSON_AddNumberToObject(o, "tx_split", s->tx_split);
    cJSON_AddNumberToObject(o, "ptt_mode", s->ptt_mode);
    cJSON_AddNumberToObject(o, "tx_mod_meter", s->tx_mod_meter);
    cJSON_AddNumberToObject(o, "mic_gain", s->mic_gain);
    cJSON_AddNumberToObject(o, "tx_deviation", s->tx_deviation);
    cJSON_AddNumberToObject(o, "xtal671_defunct", s->xtal671_defunct);
    cJSON_AddNumberToObject(o, "batt_style", s->batt_style);
    cJSON_AddNumberToObject(o, "scan_range", s->scan_range);
    cJSON_AddNumberToObject(o, "scan_persist", s->scan_persist);
    cJSON_AddNumberToObject(o, "scan_resume", s->scan_resume);
    cJSON_AddNumberToObject(o, "ultra_scan", s->ultra_scan);
    cJSON_AddNumberToObject(o, "tone_monitor", s->tone_monitor);
    cJSON_AddNumberToObject(o, "lcd_brightness", s->lcd_brightness);
    cJSON_AddNumberToObject(o, "lcd_timeout", s->lcd_timeout);
    cJSON_AddNumberToObject(o, "breathe", s->breathe);
    cJSON_AddNumberToObject(o, "dtmf_dev", s->dtmf_dev);
    cJSON_AddNumberToObject(o, "gamma", s->gamma);
    cJSON_AddNumberToObject(o, "repeater_tone", s->repeater_tone);

    cJSON *vs = cJSON_CreateArray();
    cJSON_AddItemToArray(vs, vfo_state_to_json(&s->vfo_state[0]));
    cJSON_AddItemToArray(vs, vfo_state_to_json(&s->vfo_state[1]));
    cJSON_AddItemToObject(o, "vfo_state", vs);

    cJSON_AddNumberToObject(o, "key_lock", s->key_lock);
    cJSON_AddNumberToObject(o, "bluetooth", s->bluetooth);
    cJSON_AddNumberToObject(o, "power_save", s->power_save);
    cJSON_AddNumberToObject(o, "key_tones", s->key_tones);
    cJSON_AddNumberToObject(o, "ste", s->ste);
    cJSON_AddNumberToObject(o, "rf_gain", s->rf_gain);
    cJSON_AddNumberToObject(o, "sbar_style", s->sbar_style);
    cJSON_AddNumberToObject(o, "sq_noise_lev", s->sq_noise_lev);
    cJSON_AddNumberToObject(o, "last_fmt_hz", s->last_fmt_hz);
    cJSON_AddNumberToObject(o, "vox", s->vox);
    cJSON_AddNumberToObject(o, "vox_tail", s->vox_tail);
    cJSON_AddNumberToObject(o, "tx_timeout", s->tx_timeout);
    cJSON_AddNumberToObject(o, "dimmer", s->dimmer);
    cJSON_AddNumberToObject(o, "dtmf_speed", s->dtmf_speed);
    cJSON_AddNumberToObject(o, "noise_gate", s->noise_gate);
    cJSON_AddNumberToObject(o, "scan_update", s->scan_update);
    cJSON_AddNumberToObject(o, "asl", s->asl);
    cJSON_AddNumberToObject(o, "disable_fmt", s->disable_fmt);
    cJSON_AddNumberToObject(o, "pin", s->pin);
    cJSON_AddNumberToObject(o, "pin_action", s->pin_action);
    cJSON_AddNumberToObject(o, "lcd_inverted", s->lcd_inverted);
    cJSON_AddNumberToObject(o, "af_filters", s->af_filters);
    cJSON_AddNumberToObject(o, "if_freq", s->if_freq);
    cJSON_AddNumberToObject(o, "sbar_always_on", s->sbar_always_on);
    cJSON_AddNumberToObject(o, "locked_vfo", s->locked_vfo);
    cJSON_AddNumberToObject(o, "vfo_lock_active", s->vfo_lock_active);
    cJSON_AddNumberToObject(o, "dual_watch_delay", s->dual_watch_delay);
    cJSON_AddNumberToObject(o, "sub_tone_deviation", s->sub_tone_deviation);

    char *filler = bytes_to_hex(s->filler, sizeof(s->filler));
    if (filler) {
        cJSON_AddStringToObject(o, "filler_hex", filler);
        free(filler);
    }
    return o;
}

static uint8_t json_u8(cJSON *o, const char *key, uint8_t def)
{
    cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(n) ? (uint8_t)n->valuedouble : def;
}

static uint16_t json_u16(cJSON *o, const char *key, uint16_t def)
{
    cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(n) ? (uint16_t)n->valuedouble : def;
}

static uint32_t json_u32(cJSON *o, const char *key, uint32_t def)
{
    cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(n) ? (uint32_t)n->valuedouble : def;
}

static int8_t json_i8(cJSON *o, const char *key, int8_t def)
{
    cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(n) ? (int8_t)n->valuedouble : def;
}

static int settings_from_json(cJSON *o, struct nf_settings *s)
{
    memset(s, 0, sizeof(*s));
    if (!cJSON_IsObject(o))
        return -1;

    s->magic = json_u16(o, "magic", NF_SETTINGS_MAGIC);
    s->squelch = json_u8(o, "squelch", 0);
    s->dual_watch = json_u8(o, "dual_watch", 0);
    s->auto_floor = json_u8(o, "auto_floor", 0);
    s->active_vfo = json_u8(o, "active_vfo", 0);
    s->step = json_u16(o, "step", 12500);
    s->rx_split = json_u16(o, "rx_split", 0);
    s->tx_split = json_u16(o, "tx_split", 0);
    s->ptt_mode = json_u8(o, "ptt_mode", 0);
    s->tx_mod_meter = json_u8(o, "tx_mod_meter", 0);
    s->mic_gain = json_u8(o, "mic_gain", 0);
    s->tx_deviation = json_u8(o, "tx_deviation", 0);
    s->xtal671_defunct = json_i8(o, "xtal671_defunct", 0);
    s->batt_style = json_u8(o, "batt_style", 0);
    s->scan_range = json_u16(o, "scan_range", 0);
    s->scan_persist = json_u16(o, "scan_persist", 0);
    s->scan_resume = json_u8(o, "scan_resume", 0);
    s->ultra_scan = json_u8(o, "ultra_scan", 0);
    s->tone_monitor = json_u8(o, "tone_monitor", 0);
    s->lcd_brightness = json_u8(o, "lcd_brightness", 0);
    s->lcd_timeout = json_u8(o, "lcd_timeout", 0);
    s->breathe = json_u8(o, "breathe", 0);
    s->dtmf_dev = json_u8(o, "dtmf_dev", 0);
    s->gamma = json_u8(o, "gamma", 0);
    s->repeater_tone = json_u16(o, "repeater_tone", 0);

    cJSON *vs = cJSON_GetObjectItemCaseSensitive(o, "vfo_state");
    if (cJSON_IsArray(vs)) {
        cJSON *a = cJSON_GetArrayItem(vs, 0);
        cJSON *b = cJSON_GetArrayItem(vs, 1);
        if (a)
            vfo_state_from_json(a, &s->vfo_state[0]);
        if (b)
            vfo_state_from_json(b, &s->vfo_state[1]);
    }

    s->key_lock = json_u8(o, "key_lock", 0);
    s->bluetooth = json_u8(o, "bluetooth", 0);
    s->power_save = json_u8(o, "power_save", 0);
    s->key_tones = json_u8(o, "key_tones", 0);
    s->ste = json_u8(o, "ste", 0);
    s->rf_gain = json_u8(o, "rf_gain", 0);
    s->sbar_style = json_u8(o, "sbar_style", 0);
    s->sq_noise_lev = json_u8(o, "sq_noise_lev", 0);
    s->last_fmt_hz = json_u32(o, "last_fmt_hz", 0);
    s->vox = json_u8(o, "vox", 0);
    s->vox_tail = json_u16(o, "vox_tail", 0);
    s->tx_timeout = json_u8(o, "tx_timeout", 0);
    s->dimmer = json_u8(o, "dimmer", 0);
    s->dtmf_speed = json_u8(o, "dtmf_speed", 0);
    s->noise_gate = json_u8(o, "noise_gate", 0);
    s->scan_update = json_u8(o, "scan_update", 0);
    s->asl = json_u8(o, "asl", 0);
    s->disable_fmt = json_u8(o, "disable_fmt", 0);
    s->pin = json_u16(o, "pin", 0);
    s->pin_action = json_u8(o, "pin_action", 0);
    s->lcd_inverted = json_u8(o, "lcd_inverted", 0);
    s->af_filters = json_u8(o, "af_filters", 0);
    s->if_freq = json_u8(o, "if_freq", 0);
    s->sbar_always_on = json_u8(o, "sbar_always_on", 0);
    s->locked_vfo = json_u8(o, "locked_vfo", 0);
    s->vfo_lock_active = json_u8(o, "vfo_lock_active", 0);
    s->dual_watch_delay = json_u8(o, "dual_watch_delay", 0);
    s->sub_tone_deviation = json_u8(o, "sub_tone_deviation", 0);

    cJSON *fh = cJSON_GetObjectItemCaseSensitive(o, "filler_hex");
    if (cJSON_IsString(fh) && fh->valuestring)
        hex_to_bytes(fh->valuestring, s->filler, sizeof(s->filler));
    else
        memset(s->filler, 0, sizeof(s->filler));
    return 0;
}

static cJSON *band_plan_to_json(const struct nf_band_plan *bp, int index)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "index", index);
    cJSON_AddBoolToObject(o, "empty", bp->empty);
    if (bp->empty)
        return o;
    cJSON_AddNumberToObject(o, "start_hz", bp->start_hz);
    cJSON_AddNumberToObject(o, "end_hz", bp->end_hz);
    cJSON_AddNumberToObject(o, "max_power", bp->max_power);
    cJSON_AddBoolToObject(o, "tx_allowed", bp->tx_allowed);
    cJSON_AddBoolToObject(o, "wrap", bp->wrap);
    cJSON_AddNumberToObject(o, "modulation", bp->modulation);
    cJSON_AddNumberToObject(o, "bandwidth", bp->bandwidth);
    return o;
}

static int band_plan_from_json(cJSON *o, struct nf_band_plan *bp)
{
    memset(bp, 0, sizeof(*bp));
    bp->empty = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "empty"));
    if (bp->empty)
        return 0;
    bp->start_hz = json_u32(o, "start_hz", 0);
    bp->end_hz = json_u32(o, "end_hz", 0);
    bp->max_power = json_u8(o, "max_power", 0);
    bp->tx_allowed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "tx_allowed"));
    bp->wrap = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "wrap"));
    bp->modulation = json_u8(o, "modulation", 0);
    bp->bandwidth = json_u8(o, "bandwidth", 0);
    if (bp->start_hz == 0 && bp->end_hz == 0)
        bp->empty = 1;
    return 0;
}

static cJSON *scan_preset_to_json(const struct nf_scan_preset *sp, int index)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "index", index);
    cJSON_AddBoolToObject(o, "empty", sp->empty);
    if (sp->empty)
        return o;
    cJSON_AddNumberToObject(o, "start_hz", sp->start_hz);
    cJSON_AddNumberToObject(o, "range_10khz", sp->range_10khz);
    cJSON_AddNumberToObject(o, "step_hz", sp->step_hz);
    cJSON_AddNumberToObject(o, "resume", sp->resume);
    cJSON_AddNumberToObject(o, "persist", sp->persist);
    cJSON_AddNumberToObject(o, "modulation", sp->modulation);
    cJSON_AddNumberToObject(o, "ultrascan", sp->ultrascan);
    cJSON_AddStringToObject(o, "label", sp->label);
    return o;
}

static int scan_preset_from_json(cJSON *o, struct nf_scan_preset *sp)
{
    memset(sp, 0, sizeof(*sp));
    sp->empty = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "empty"));
    if (sp->empty)
        return 0;
    sp->start_hz = json_u32(o, "start_hz", 0);
    sp->range_10khz = json_u16(o, "range_10khz", 0);
    sp->step_hz = json_u32(o, "step_hz", 0);
    sp->resume = json_u8(o, "resume", 0);
    sp->persist = json_u8(o, "persist", 0);
    sp->modulation = json_u8(o, "modulation", 0);
    sp->ultrascan = json_u8(o, "ultrascan", 0);
    cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "label");
    if (cJSON_IsString(s) && s->valuestring)
        snprintf(sp->label, sizeof(sp->label), "%s", s->valuestring);
    if (sp->start_hz == 0)
        sp->empty = 1;
    return 0;
}

char *nf_codeplug_to_json(const struct nf_image *img)
{
    cJSON *root = cJSON_CreateObject();
    if (!root)
        return NULL;

    cJSON_AddStringToObject(root, "format", "nicfw-codeplug");
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddStringToObject(root, "endian",
                            img->endian == NF_ENDIAN_BIG ? "big" : "little");

    struct nf_channel vfo;
    if (nf_channel_from_image(img, 0, &vfo) == 0)
        cJSON_AddItemToObject(root, "vfo_a", channel_to_json(&vfo));
    if (nf_channel_from_image(img, -1, &vfo) == 0)
        cJSON_AddItemToObject(root, "vfo_b", channel_to_json(&vfo));

    cJSON *ch_arr = cJSON_CreateArray();
    for (int i = 1; i <= NF_NUM_CHANNELS; i++) {
        struct nf_channel ch;
        if (nf_channel_from_image(img, i, &ch) != 0)
            continue;
        if (!ch.empty)
            cJSON_AddItemToArray(ch_arr, channel_to_json(&ch));
    }
    cJSON_AddItemToObject(root, "channels", ch_arr);

    struct nf_settings settings;
    if (nf_settings_from_image(img, &settings) == 0)
        cJSON_AddItemToObject(root, "settings", settings_to_json(&settings));

    struct nf_band_plan plans[NF_NUM_BAND_PLANS];
    nf_band_plans_from_image(img, plans);
    cJSON *bp_arr = cJSON_CreateArray();
    for (int i = 0; i < NF_NUM_BAND_PLANS; i++)
        cJSON_AddItemToArray(bp_arr, band_plan_to_json(&plans[i], i));
    cJSON_AddItemToObject(root, "band_plans", bp_arr);

    struct nf_scan_preset presets[NF_NUM_SCAN_PRESETS];
    nf_scan_presets_from_image(img, presets);
    cJSON *sp_arr = cJSON_CreateArray();
    for (int i = 0; i < NF_NUM_SCAN_PRESETS; i++)
        cJSON_AddItemToArray(sp_arr, scan_preset_to_json(&presets[i], i));
    cJSON_AddItemToObject(root, "scan_presets", sp_arr);

    char labels[NF_NUM_GROUP_LABELS][NF_GROUP_LABEL_LEN];
    nf_group_labels_from_image(img, labels);
    cJSON *gl = cJSON_CreateArray();
    for (int i = 0; i < NF_NUM_GROUP_LABELS; i++)
        cJSON_AddItemToArray(gl, cJSON_CreateString(labels[i]));
    cJSON_AddItemToObject(root, "group_labels", gl);

    struct nf_calibration cal;
    nf_calibration_from_image(img, &cal);
    cJSON *co = cJSON_CreateObject();
    cJSON_AddNumberToObject(co, "xtal671", cal.xtal671);
    cJSON_AddNumberToObject(co, "max_power_watts_uhf", cal.max_power_watts_uhf);
    cJSON_AddNumberToObject(co, "max_power_setting_uhf", cal.max_power_setting_uhf);
    cJSON_AddNumberToObject(co, "max_power_watts_vhf", cal.max_power_watts_vhf);
    cJSON_AddNumberToObject(co, "max_power_setting_vhf", cal.max_power_setting_vhf);
    cJSON_AddItemToObject(root, "calibration", co);

    char *vhf = bytes_to_hex(img->data + 0x1E00, 256);
    char *uhf = bytes_to_hex(img->data + 0x1F00, 256);
    if (vhf) {
        cJSON_AddStringToObject(root, "power_table_vhf_hex", vhf);
        free(vhf);
    }
    if (uhf) {
        cJSON_AddStringToObject(root, "power_table_uhf_hex", uhf);
        free(uhf);
    }

    char *out = cJSON_Print(root);
    cJSON_Delete(root);
    return out;
}

int nf_codeplug_from_json(struct nf_image *img, const char *json,
                          const struct nf_image *base, const char **warning)
{
    if (warning)
        *warning = NULL;

    cJSON *root = cJSON_Parse(json);
    if (!root)
        return -1;

    if (base)
        *img = *base;
    else
        nf_image_init(img);

    struct nf_image base_copy;
    int have_base_copy = 0;
    if (base) {
        base_copy = *base;
        have_base_copy = 1;
    }

    cJSON *endian = cJSON_GetObjectItemCaseSensitive(root, "endian");
    if (cJSON_IsString(endian) && endian->valuestring) {
        if (strcmp(endian->valuestring, "little") == 0)
            img->endian = NF_ENDIAN_LITTLE;
        else
            img->endian = NF_ENDIAN_BIG;
    }

    cJSON *vfo = cJSON_GetObjectItemCaseSensitive(root, "vfo_a");
    if (cJSON_IsObject(vfo)) {
        struct nf_channel ch;
        if (channel_from_json(vfo, &ch) == 0) {
            ch.number = 0;
            nf_channel_to_image(img, &ch);
        }
    }
    vfo = cJSON_GetObjectItemCaseSensitive(root, "vfo_b");
    if (cJSON_IsObject(vfo)) {
        struct nf_channel ch;
        if (channel_from_json(vfo, &ch) == 0) {
            ch.number = -1;
            nf_channel_to_image(img, &ch);
        }
    }

    /* Channels array is authoritative for memory 1–198 when present. */
    cJSON *channels = cJSON_GetObjectItemCaseSensitive(root, "channels");
    if (cJSON_IsArray(channels)) {
        memset(img->data + 0x0040, 0xff, (size_t)NF_NUM_CHANNELS * 32u);
        cJSON *it;
        cJSON_ArrayForEach(it, channels) {
            struct nf_channel ch;
            if (channel_from_json(it, &ch) != 0)
                continue;
            if (ch.number < 1 || ch.number > NF_NUM_CHANNELS)
                continue;
            if (ch.empty)
                continue;
            nf_channel_to_image(img, &ch);
        }
    } else if (!base) {
        memset(img->data + 0x0040, 0xff, (size_t)NF_NUM_CHANNELS * 32u);
    }

    cJSON *settings_j = cJSON_GetObjectItemCaseSensitive(root, "settings");
    if (cJSON_IsObject(settings_j)) {
        struct nf_settings settings;
        if (settings_from_json(settings_j, &settings) == 0)
            nf_settings_to_image(img, &settings);
    }

    struct nf_band_plan plans[NF_NUM_BAND_PLANS];
    for (int i = 0; i < NF_NUM_BAND_PLANS; i++) {
        memset(&plans[i], 0, sizeof(plans[i]));
        plans[i].empty = 1;
    }
    cJSON *bp_arr = cJSON_GetObjectItemCaseSensitive(root, "band_plans");
    if (cJSON_IsArray(bp_arr)) {
        cJSON *it;
        cJSON_ArrayForEach(it, bp_arr) {
            cJSON *idx = cJSON_GetObjectItemCaseSensitive(it, "index");
            int i = cJSON_IsNumber(idx) ? (int)idx->valuedouble : -1;
            if (i < 0 || i >= NF_NUM_BAND_PLANS)
                continue;
            band_plan_from_json(it, &plans[i]);
        }
    }
    nf_band_plans_to_image(img, plans);

    struct nf_scan_preset presets[NF_NUM_SCAN_PRESETS];
    for (int i = 0; i < NF_NUM_SCAN_PRESETS; i++) {
        memset(&presets[i], 0, sizeof(presets[i]));
        presets[i].empty = 1;
    }
    cJSON *sp_arr = cJSON_GetObjectItemCaseSensitive(root, "scan_presets");
    if (cJSON_IsArray(sp_arr)) {
        cJSON *it;
        cJSON_ArrayForEach(it, sp_arr) {
            cJSON *idx = cJSON_GetObjectItemCaseSensitive(it, "index");
            int i = cJSON_IsNumber(idx) ? (int)idx->valuedouble : -1;
            if (i < 0 || i >= NF_NUM_SCAN_PRESETS)
                continue;
            scan_preset_from_json(it, &presets[i]);
        }
    }
    nf_scan_presets_to_image(img, presets);

    char labels[NF_NUM_GROUP_LABELS][NF_GROUP_LABEL_LEN];
    memset(labels, 0, sizeof(labels));
    cJSON *gl = cJSON_GetObjectItemCaseSensitive(root, "group_labels");
    if (cJSON_IsArray(gl)) {
        int i = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, gl) {
            if (i >= NF_NUM_GROUP_LABELS)
                break;
            if (cJSON_IsString(it) && it->valuestring)
                snprintf(labels[i], NF_GROUP_LABEL_LEN, "%s", it->valuestring);
            i++;
        }
    }
    nf_group_labels_to_image(img, labels);

    cJSON *cal_j = cJSON_GetObjectItemCaseSensitive(root, "calibration");
    if (cJSON_IsObject(cal_j)) {
        struct nf_calibration cal = {0};
        cal.xtal671 = json_i8(cal_j, "xtal671", 0);
        cal.max_power_watts_uhf = json_u8(cal_j, "max_power_watts_uhf", 0);
        cal.max_power_setting_uhf = json_u8(cal_j, "max_power_setting_uhf", 0);
        cal.max_power_watts_vhf = json_u8(cal_j, "max_power_watts_vhf", 0);
        cal.max_power_setting_vhf = json_u8(cal_j, "max_power_setting_vhf", 0);
        nf_calibration_to_image(img, &cal);
    }

    int had_vhf_hex = 0, had_uhf_hex = 0;
    cJSON *pt = cJSON_GetObjectItemCaseSensitive(root, "power_table_vhf_hex");
    if (cJSON_IsString(pt) && pt->valuestring) {
        if (hex_to_bytes(pt->valuestring, img->data + NF_POWER_VHF_OFFSET, NF_POWER_TABLE_SIZE) == 0)
            had_vhf_hex = 1;
    }
    pt = cJSON_GetObjectItemCaseSensitive(root, "power_table_uhf_hex");
    if (cJSON_IsString(pt) && pt->valuestring) {
        if (hex_to_bytes(pt->valuestring, img->data + NF_POWER_UHF_OFFSET, NF_POWER_TABLE_SIZE) == 0)
            had_uhf_hex = 1;
    }

    if (have_base_copy && nf_image_preserve_power_tables(img, &base_copy)) {
        if (warning)
            *warning = "restored power tables from base image (JSON would have cleared them)";
    } else if (!base && (!had_vhf_hex || !had_uhf_hex)) {
        if (warning)
            *warning = "import without -b and incomplete power_table_*_hex; "
                       "PA calibration may be missing — prefer nicfw import -b BASE.h3cp";
    } else if (!nf_image_power_tables_documented(img)) {
        if (warning)
            *warning = "power table magic missing (docs expect 0x57/0xD1); "
                       "some live radios also store blank tables";
    }

    /* Preserve calibration from base if JSON omitted it and result wiped nonzero cal. */
    if (have_base_copy && !cJSON_IsObject(cal_j)) {
        memcpy(img->data + NF_CALIBRATION_OFFSET,
               base_copy.data + NF_CALIBRATION_OFFSET, 5);
    }

    cJSON_Delete(root);
    return 0;
}
