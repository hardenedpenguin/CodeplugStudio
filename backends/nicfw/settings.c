#include "settings.h"

#include <string.h>

int nf_settings_decode(const uint8_t block[NF_SETTINGS_SIZE], enum nf_endian endian,
                       struct nf_settings *out)
{
    memset(out, 0, sizeof(*out));
    out->magic = nf_rd_u16(block + 0x00, endian);
    out->squelch = block[0x02];
    out->dual_watch = block[0x03];
    out->auto_floor = block[0x04];
    out->active_vfo = block[0x05];
    out->step = nf_rd_u16(block + 0x06, endian);
    out->rx_split = nf_rd_u16(block + 0x08, endian);
    out->tx_split = nf_rd_u16(block + 0x0a, endian);
    out->ptt_mode = block[0x0c];
    out->tx_mod_meter = block[0x0d];
    out->mic_gain = block[0x0e];
    out->tx_deviation = block[0x0f];
    out->xtal671_defunct = (int8_t)block[0x10];
    out->batt_style = block[0x11];
    out->scan_range = nf_rd_u16(block + 0x12, endian);
    out->scan_persist = nf_rd_u16(block + 0x14, endian);
    out->scan_resume = block[0x16];
    out->ultra_scan = block[0x17];
    out->tone_monitor = block[0x18];
    out->lcd_brightness = block[0x19];
    out->lcd_timeout = block[0x1a];
    out->breathe = block[0x1b];
    out->dtmf_dev = block[0x1c];
    out->gamma = block[0x1d];
    out->repeater_tone = nf_rd_u16(block + 0x1e, endian);

    for (int v = 0; v < 2; v++) {
        const uint8_t *base = block + 0x20 + (size_t)v * 19u;
        out->vfo_state[v].group = base[0];
        out->vfo_state[v].last_group = base[1];
        memcpy(out->vfo_state[v].group_mode_channels, base + 2, 16);
        out->vfo_state[v].mode = base[18];
    }

    out->key_lock = block[0x46];
    out->bluetooth = block[0x47];
    out->power_save = block[0x48];
    out->key_tones = block[0x49];
    out->ste = block[0x4a];
    out->rf_gain = block[0x4b];
    out->sbar_style = block[0x4c];
    out->sq_noise_lev = block[0x4d];
    {
        uint32_t raw = nf_rd_u32(block + 0x4e, endian);
        /* Unprogrammed EEPROM is 0xFFFFFFFF; avoid u32 overflow on *10. */
        out->last_fmt_hz = (raw == 0xffffffffu) ? 0u : raw * 10u;
    }
    out->vox = block[0x52];
    out->vox_tail = nf_rd_u16(block + 0x53, endian);
    out->tx_timeout = block[0x55];
    out->dimmer = block[0x56];
    out->dtmf_speed = block[0x57];
    out->noise_gate = block[0x58];
    out->scan_update = block[0x59];
    out->asl = block[0x5a];
    out->disable_fmt = block[0x5b];
    out->pin = nf_rd_u16(block + 0x5c, endian);
    out->pin_action = block[0x5e];
    out->lcd_inverted = block[0x5f];
    out->af_filters = block[0x60];
    out->if_freq = block[0x61];
    out->sbar_always_on = block[0x62];
    out->locked_vfo = block[0x63];
    out->vfo_lock_active = block[0x64];
    out->dual_watch_delay = block[0x65];
    out->sub_tone_deviation = block[0x66];
    memcpy(out->filler, block + 0x67, 25);
    return 0;
}

int nf_settings_encode(const struct nf_settings *in, enum nf_endian endian,
                       uint8_t block[NF_SETTINGS_SIZE])
{
    memset(block, 0xff, NF_SETTINGS_SIZE);
    nf_wr_u16(block + 0x00, in->magic ? in->magic : NF_SETTINGS_MAGIC, endian);
    block[0x02] = in->squelch;
    block[0x03] = in->dual_watch;
    block[0x04] = in->auto_floor;
    block[0x05] = in->active_vfo;
    nf_wr_u16(block + 0x06, in->step, endian);
    nf_wr_u16(block + 0x08, in->rx_split, endian);
    nf_wr_u16(block + 0x0a, in->tx_split, endian);
    block[0x0c] = in->ptt_mode;
    block[0x0d] = in->tx_mod_meter;
    block[0x0e] = in->mic_gain;
    block[0x0f] = in->tx_deviation;
    block[0x10] = (uint8_t)in->xtal671_defunct;
    block[0x11] = in->batt_style;
    nf_wr_u16(block + 0x12, in->scan_range, endian);
    nf_wr_u16(block + 0x14, in->scan_persist, endian);
    block[0x16] = in->scan_resume;
    block[0x17] = in->ultra_scan;
    block[0x18] = in->tone_monitor;
    block[0x19] = in->lcd_brightness;
    block[0x1a] = in->lcd_timeout;
    block[0x1b] = in->breathe;
    block[0x1c] = in->dtmf_dev;
    block[0x1d] = in->gamma;
    nf_wr_u16(block + 0x1e, in->repeater_tone, endian);

    for (int v = 0; v < 2; v++) {
        uint8_t *base = block + 0x20 + (size_t)v * 19u;
        base[0] = in->vfo_state[v].group;
        base[1] = in->vfo_state[v].last_group;
        memcpy(base + 2, in->vfo_state[v].group_mode_channels, 16);
        base[18] = in->vfo_state[v].mode;
    }

    block[0x46] = in->key_lock;
    block[0x47] = in->bluetooth;
    block[0x48] = in->power_save;
    block[0x49] = in->key_tones;
    block[0x4a] = in->ste;
    block[0x4b] = in->rf_gain;
    block[0x4c] = in->sbar_style;
    block[0x4d] = in->sq_noise_lev;
    nf_wr_u32(block + 0x4e, in->last_fmt_hz ? (in->last_fmt_hz / 10u) : 0xffffffffu, endian);
    block[0x52] = in->vox;
    nf_wr_u16(block + 0x53, in->vox_tail, endian);
    block[0x55] = in->tx_timeout;
    block[0x56] = in->dimmer;
    block[0x57] = in->dtmf_speed;
    block[0x58] = in->noise_gate;
    block[0x59] = in->scan_update;
    block[0x5a] = in->asl;
    block[0x5b] = in->disable_fmt;
    nf_wr_u16(block + 0x5c, in->pin, endian);
    block[0x5e] = in->pin_action;
    block[0x5f] = in->lcd_inverted;
    block[0x60] = in->af_filters;
    block[0x61] = in->if_freq;
    block[0x62] = in->sbar_always_on;
    block[0x63] = in->locked_vfo;
    block[0x64] = in->vfo_lock_active;
    block[0x65] = in->dual_watch_delay;
    block[0x66] = in->sub_tone_deviation;
    memcpy(block + 0x67, in->filler, 25);
    return 0;
}

int nf_settings_from_image(const struct nf_image *img, struct nf_settings *out)
{
    return nf_settings_decode(img->data + NF_SETTINGS_OFFSET, img->endian, out);
}

int nf_settings_to_image(struct nf_image *img, const struct nf_settings *in)
{
    return nf_settings_encode(in, img->endian, img->data + NF_SETTINGS_OFFSET);
}

static int all_ff(const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (p[i] != 0xff)
            return 0;
    }
    return 1;
}

int nf_band_plan_decode(const uint8_t raw[NF_BAND_PLAN_SIZE], enum nf_endian endian,
                        struct nf_band_plan *out)
{
    memset(out, 0, sizeof(*out));
    out->empty = all_ff(raw, NF_BAND_PLAN_SIZE) ||
                 (nf_rd_u32(raw + 0, endian) == 0 && nf_rd_u32(raw + 4, endian) == 0);
    if (out->empty)
        return 0;

    out->start_hz = nf_rd_u32(raw + 0, endian) * 10u;
    out->end_hz = nf_rd_u32(raw + 4, endian) * 10u;
    out->max_power = raw[8];
    uint8_t bits = raw[9];
    out->tx_allowed = bits & 0x01;
    out->wrap = (bits >> 1) & 0x01;
    out->modulation = (bits >> 2) & 0x07;
    out->bandwidth = (bits >> 5) & 0x07;
    return 0;
}

int nf_band_plan_encode(const struct nf_band_plan *in, enum nf_endian endian,
                        uint8_t raw[NF_BAND_PLAN_SIZE])
{
    if (in->empty) {
        memset(raw, 0xff, NF_BAND_PLAN_SIZE);
        return 0;
    }
    nf_wr_u32(raw + 0, in->start_hz / 10u, endian);
    nf_wr_u32(raw + 4, in->end_hz / 10u, endian);
    raw[8] = in->max_power;
    raw[9] = (uint8_t)((in->tx_allowed & 1) |
                       ((in->wrap & 1) << 1) |
                       ((in->modulation & 7) << 2) |
                       ((in->bandwidth & 7) << 5));
    return 0;
}

int nf_band_plans_from_image(const struct nf_image *img, struct nf_band_plan out[NF_NUM_BAND_PLANS])
{
    for (int i = 0; i < NF_NUM_BAND_PLANS; i++) {
        const uint8_t *raw = img->data + NF_BANDPLAN_OFFSET + 2 + (size_t)i * NF_BAND_PLAN_SIZE;
        if (nf_band_plan_decode(raw, img->endian, &out[i]) != 0)
            return -1;
    }
    return 0;
}

int nf_band_plans_to_image(struct nf_image *img, const struct nf_band_plan in[NF_NUM_BAND_PLANS])
{
    nf_wr_u16(img->data + NF_BANDPLAN_OFFSET, NF_BANDPLAN_MAGIC, img->endian);
    for (int i = 0; i < NF_NUM_BAND_PLANS; i++) {
        uint8_t *raw = img->data + NF_BANDPLAN_OFFSET + 2 + (size_t)i * NF_BAND_PLAN_SIZE;
        if (nf_band_plan_encode(&in[i], img->endian, raw) != 0)
            return -1;
    }
    return 0;
}

int nf_scan_preset_decode(const uint8_t raw[NF_SCAN_PRESET_SIZE], enum nf_endian endian,
                          struct nf_scan_preset *out)
{
    memset(out, 0, sizeof(*out));
    uint32_t start_raw = nf_rd_u32(raw + 0, endian);
    out->empty = all_ff(raw, NF_SCAN_PRESET_SIZE) || start_raw == 0;
    if (out->empty)
        return 0;

    out->start_hz = start_raw * 10u;
    out->range_10khz = nf_rd_u16(raw + 4, endian);
    out->step_hz = (uint32_t)nf_rd_u16(raw + 6, endian) * 10u;
    out->resume = raw[8];
    out->persist = raw[9];
    uint8_t bits = raw[10];
    out->modulation = bits & 0x03;
    out->ultrascan = (bits >> 2) & 0x3f;
    size_t n = 0;
    for (; n < 9 && raw[11 + n] != '\0' && raw[11 + n] != 0xff; n++)
        out->label[n] = (char)raw[11 + n];
    out->label[n] = '\0';
    return 0;
}

int nf_scan_preset_encode(const struct nf_scan_preset *in, enum nf_endian endian,
                          uint8_t raw[NF_SCAN_PRESET_SIZE])
{
    if (in->empty) {
        memset(raw, 0xff, NF_SCAN_PRESET_SIZE);
        return 0;
    }
    memset(raw, 0xff, NF_SCAN_PRESET_SIZE);
    nf_wr_u32(raw + 0, in->start_hz / 10u, endian);
    nf_wr_u16(raw + 4, in->range_10khz, endian);
    nf_wr_u16(raw + 6, (uint16_t)(in->step_hz / 10u), endian);
    raw[8] = in->resume;
    raw[9] = in->persist;
    raw[10] = (uint8_t)((in->modulation & 3) | ((in->ultrascan & 0x3f) << 2));
    size_t n = 0;
    while (n < 9 && in->label[n] != '\0')
        n++;
    memcpy(raw + 11, in->label, n);
    if (n < 9)
        raw[11 + n] = '\0';
    return 0;
}

int nf_scan_presets_from_image(const struct nf_image *img,
                               struct nf_scan_preset out[NF_NUM_SCAN_PRESETS])
{
    for (int i = 0; i < NF_NUM_SCAN_PRESETS; i++) {
        const uint8_t *raw = img->data + NF_SCAN_PRESET_OFFSET + (size_t)i * NF_SCAN_PRESET_SIZE;
        if (nf_scan_preset_decode(raw, img->endian, &out[i]) != 0)
            return -1;
    }
    return 0;
}

int nf_scan_presets_to_image(struct nf_image *img,
                             const struct nf_scan_preset in[NF_NUM_SCAN_PRESETS])
{
    for (int i = 0; i < NF_NUM_SCAN_PRESETS; i++) {
        uint8_t *raw = img->data + NF_SCAN_PRESET_OFFSET + (size_t)i * NF_SCAN_PRESET_SIZE;
        if (nf_scan_preset_encode(&in[i], img->endian, raw) != 0)
            return -1;
    }
    return 0;
}

int nf_group_labels_from_image(const struct nf_image *img,
                               char out[][NF_GROUP_LABEL_LEN])
{
    for (int i = 0; i < NF_NUM_GROUP_LABELS; i++) {
        const uint8_t *p = img->data + NF_GROUP_LABEL_OFFSET + (size_t)i * NF_GROUP_LABEL_LEN;
        size_t n = 0;
        for (; n < NF_GROUP_LABEL_LEN - 1 && p[n] != '\0' && p[n] != 0xff; n++)
            out[i][n] = (char)p[n];
        out[i][n] = '\0';
    }
    return 0;
}

int nf_group_labels_to_image(struct nf_image *img,
                             char in[][NF_GROUP_LABEL_LEN])
{
    for (int i = 0; i < NF_NUM_GROUP_LABELS; i++) {
        uint8_t *p = img->data + NF_GROUP_LABEL_OFFSET + (size_t)i * NF_GROUP_LABEL_LEN;
        memset(p, 0xff, NF_GROUP_LABEL_LEN);
        size_t n = 0;
        while (n < NF_GROUP_LABEL_LEN - 1 && in[i][n] != '\0')
            n++;
        if (n > 0) {
            memcpy(p, in[i], n);
            p[n] = '\0';
        }
    }
    return 0;
}

int nf_calibration_from_image(const struct nf_image *img, struct nf_calibration *out)
{
    const uint8_t *p = img->data + NF_CALIBRATION_OFFSET;
    out->xtal671 = (int8_t)p[0];
    out->max_power_watts_uhf = p[1];
    out->max_power_setting_uhf = p[2];
    out->max_power_watts_vhf = p[3];
    out->max_power_setting_vhf = p[4];
    return 0;
}

int nf_calibration_to_image(struct nf_image *img, const struct nf_calibration *in)
{
    uint8_t *p = img->data + NF_CALIBRATION_OFFSET;
    p[0] = (uint8_t)in->xtal671;
    p[1] = in->max_power_watts_uhf;
    p[2] = in->max_power_setting_uhf;
    p[3] = in->max_power_watts_vhf;
    p[4] = in->max_power_setting_vhf;
    return 0;
}
