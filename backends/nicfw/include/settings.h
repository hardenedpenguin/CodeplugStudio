#ifndef NICFW_SETTINGS_H
#define NICFW_SETTINGS_H

#include <stdint.h>

#include "eeprom.h"

#define NF_SETTINGS_OFFSET      0x1900u
#define NF_SETTINGS_MAGIC       0xD82Fu
#define NF_SETTINGS_SIZE        0x80u

#define NF_BANDPLAN_OFFSET      0x1A00u
#define NF_BANDPLAN_MAGIC       0xA46Du
#define NF_NUM_BAND_PLANS       20
#define NF_BAND_PLAN_SIZE       10

#define NF_SCAN_PRESET_OFFSET   0x1B00u
#define NF_NUM_SCAN_PRESETS     20
#define NF_SCAN_PRESET_SIZE     20

#define NF_GROUP_LABEL_OFFSET   0x1C90u
#define NF_NUM_GROUP_LABELS     16
#define NF_GROUP_LABEL_LEN      6

#define NF_CALIBRATION_OFFSET   0x1DFBu

struct nf_vfo_state {
    uint8_t group;                  /* 0 = channel mode, 1-15 = group mode */
    uint8_t last_group;
    uint8_t group_mode_channels[16];
    uint8_t mode;                   /* 0 = VFO, 1 = Channel/Group */
};

struct nf_settings {
    uint16_t magic;
    uint8_t  squelch;
    uint8_t  dual_watch;
    uint8_t  auto_floor;
    uint8_t  active_vfo;
    uint16_t step;                  /* Hz (e.g. 2500 = 2.5 kHz) */
    uint16_t rx_split;              /* Hz */
    uint16_t tx_split;              /* Hz */
    uint8_t  ptt_mode;
    uint8_t  tx_mod_meter;
    uint8_t  mic_gain;
    uint8_t  tx_deviation;
    int8_t   xtal671_defunct;
    uint8_t  batt_style;
    uint16_t scan_range;            /* Hz */
    uint16_t scan_persist;
    uint8_t  scan_resume;
    uint8_t  ultra_scan;
    uint8_t  tone_monitor;
    uint8_t  lcd_brightness;
    uint8_t  lcd_timeout;
    uint8_t  breathe;
    uint8_t  dtmf_dev;
    uint8_t  gamma;
    uint16_t repeater_tone;         /* CTCSS 0.1 Hz units */
    struct nf_vfo_state vfo_state[2];
    uint8_t  key_lock;
    uint8_t  bluetooth;
    uint8_t  power_save;
    uint8_t  key_tones;
    uint8_t  ste;
    uint8_t  rf_gain;
    uint8_t  sbar_style;
    uint8_t  sq_noise_lev;
    uint32_t last_fmt_hz;           /* converted from 10 Hz EEPROM units */
    uint8_t  vox;
    uint16_t vox_tail;
    uint8_t  tx_timeout;
    uint8_t  dimmer;
    uint8_t  dtmf_speed;
    uint8_t  noise_gate;
    uint8_t  scan_update;
    uint8_t  asl;
    uint8_t  disable_fmt;
    uint16_t pin;
    uint8_t  pin_action;
    uint8_t  lcd_inverted;
    uint8_t  af_filters;
    uint8_t  if_freq;
    uint8_t  sbar_always_on;
    uint8_t  locked_vfo;
    uint8_t  vfo_lock_active;
    uint8_t  dual_watch_delay;
    uint8_t  sub_tone_deviation;
    uint8_t  filler[25];            /* opaque 0x67..0x7F (incl. AM AGC etc.) */
};

struct nf_band_plan {
    uint32_t start_hz;
    uint32_t end_hz;
    uint8_t  max_power;
    uint8_t  tx_allowed;
    uint8_t  wrap;
    uint8_t  modulation;            /* 3-bit */
    uint8_t  bandwidth;             /* 3-bit */
    int      empty;
};

struct nf_scan_preset {
    uint32_t start_hz;
    uint16_t range_10khz;           /* end = start + range * 10 kHz */
    uint32_t step_hz;               /* from 10 Hz EEPROM units */
    uint8_t  resume;
    uint8_t  persist;
    uint8_t  modulation;            /* bits 0-1 */
    uint8_t  ultrascan;             /* bits 2-7 in EEPROM */
    char     label[10];
    int      empty;
};

struct nf_calibration {
    int8_t  xtal671;
    uint8_t max_power_watts_uhf;    /* 0.1 W units */
    uint8_t max_power_setting_uhf;
    uint8_t max_power_watts_vhf;
    uint8_t max_power_setting_vhf;
};

int nf_settings_decode(const uint8_t block[NF_SETTINGS_SIZE], enum nf_endian endian,
                       struct nf_settings *out);
int nf_settings_encode(const struct nf_settings *in, enum nf_endian endian,
                       uint8_t block[NF_SETTINGS_SIZE]);
int nf_settings_from_image(const struct nf_image *img, struct nf_settings *out);
int nf_settings_to_image(struct nf_image *img, const struct nf_settings *in);

int nf_band_plan_decode(const uint8_t raw[NF_BAND_PLAN_SIZE], enum nf_endian endian,
                        struct nf_band_plan *out);
int nf_band_plan_encode(const struct nf_band_plan *in, enum nf_endian endian,
                        uint8_t raw[NF_BAND_PLAN_SIZE]);
int nf_band_plans_from_image(const struct nf_image *img, struct nf_band_plan out[NF_NUM_BAND_PLANS]);
int nf_band_plans_to_image(struct nf_image *img, const struct nf_band_plan in[NF_NUM_BAND_PLANS]);

int nf_scan_preset_decode(const uint8_t raw[NF_SCAN_PRESET_SIZE], enum nf_endian endian,
                          struct nf_scan_preset *out);
int nf_scan_preset_encode(const struct nf_scan_preset *in, enum nf_endian endian,
                          uint8_t raw[NF_SCAN_PRESET_SIZE]);
int nf_scan_presets_from_image(const struct nf_image *img,
                               struct nf_scan_preset out[NF_NUM_SCAN_PRESETS]);
int nf_scan_presets_to_image(struct nf_image *img,
                             const struct nf_scan_preset in[NF_NUM_SCAN_PRESETS]);

int nf_group_labels_from_image(const struct nf_image *img,
                               char out[][NF_GROUP_LABEL_LEN]);
int nf_group_labels_to_image(struct nf_image *img,
                             char in[][NF_GROUP_LABEL_LEN]);

int nf_calibration_from_image(const struct nf_image *img, struct nf_calibration *out);
int nf_calibration_to_image(struct nf_image *img, const struct nf_calibration *in);

#endif /* NICFW_SETTINGS_H */
