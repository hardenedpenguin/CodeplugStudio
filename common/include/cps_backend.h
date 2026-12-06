/* Shared Codeplug Studio types — backend plugin interface. */
#ifndef CPS_BACKEND_H
#define CPS_BACKEND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum cps_capability {
	CPS_CAP_CHANNELS_ANALOG = 1u << 0,
	CPS_CAP_CHANNELS_DMR = 1u << 1,
	CPS_CAP_CONTACTS = 1u << 2,
	CPS_CAP_ZONES = 1u << 3,
	CPS_CAP_SCAN_LISTS = 1u << 4,
	CPS_CAP_RADIO_IDS = 1u << 5,
	CPS_CAP_APRS = 1u << 6,
	CPS_CAP_BAND_PLANS = 1u << 7,
	CPS_CAP_POWER_TABLES = 1u << 8,
	CPS_CAP_SETTINGS = 1u << 9,
	CPS_CAP_RX_GROUPS = 1u << 10,
	CPS_CAP_CALLSIGN_DB = 1u << 11, /* radio callsign / user DB upload */
};

/*
 * Selective radio I/O masks for backends that support partial dump/restore
 * (AnyTone). Unimplemented backends ignore these and treat read/write as full.
 *
 * CPS_IO_BASIC skips the digital contact DB (~2.5 MiB on D878) — radio keeps
 * existing contacts when those segments are not written.
 */
enum cps_io_part {
	CPS_IO_CHANNELS = 1u << 0,
	CPS_IO_ZONES = 1u << 1,
	CPS_IO_SCAN_LISTS = 1u << 2,
	CPS_IO_CONTACTS = 1u << 3, /* digital (and analog DTMF) contact banks */
	CPS_IO_RX_GROUPS = 1u << 4,
	CPS_IO_RADIO_IDS = 1u << 5,
	CPS_IO_SETTINGS = 1u << 6,
	CPS_IO_MISC = 1u << 7,
};
#define CPS_IO_BASIC                                                               \
	(CPS_IO_CHANNELS | CPS_IO_ZONES | CPS_IO_SCAN_LISTS | CPS_IO_RX_GROUPS |   \
	 CPS_IO_RADIO_IDS | CPS_IO_SETTINGS | CPS_IO_MISC)
#define CPS_IO_ALL (CPS_IO_BASIC | CPS_IO_CONTACTS)

struct cps_identity {
	char vendor[32];
	char model[32];
	char firmware[32];
	char backend_id[32];
};

/* UI-facing channel row (backends map native layouts into this). */
struct cps_channel {
	int number; /* 1-based memory; 0 / negative = VFO if backend uses them */
	char name[32];
	uint32_t rx_hz;
	uint32_t tx_hz;
	uint16_t rx_tone;
	uint16_t tx_tone;
	uint8_t tx_power;
	int modulation; /* backend-defined; nicFW: 0 Auto 1 FM 2 AM 3 USB */
	int bandwidth; /* backend-defined; nicFW: 0 wide 1 narrow */
	char groups[8];
	int empty;
	/* AnyTone DMR refs: 1-based slot numbers; 0 = none */
	int contact;
	int radio_id;
	int scan_list;
	int rx_group;
	uint8_t color_code; /* 0–15 (also OpenRTX M17 CAN when modulation=M17) */
	uint8_t timeslot; /* 1 or 2 */
	uint8_t rx_only;
	/* AnyTone admit criterion: 0 Always, 1 Channel free, 2 Diff CC/tone, 3 Same CC */
	uint8_t admit;
	/* OpenRTX M17 channel info (ignored by other backends) */
	uint8_t m17_mode; /* 1 voice, 2 data, 3 voice+data */
	uint8_t m17_encr; /* 0 plain, 1 scrambler, 2 AES */
	uint8_t m17_gps; /* 0 off, 1 embed GPS */
	/* OpenRTX OBCF extras (ignored by other backends) */
	char descr[32];
	uint8_t has_geo; /* 1 when lat/lon/alt below are valid */
	double lat;
	double lon;
	int16_t alt_m; /* meters MSL */
};

/* Subset of radio settings shared by capability pages.
 * Fields after intro_line2 are used by TYT; nicFW leaves them unused. */
struct cps_settings {
	uint8_t squelch;
	uint8_t dual_watch;
	uint8_t active_vfo;
	uint16_t step_hz;
	uint8_t mic_gain;
	uint8_t lcd_brightness;
	uint8_t lcd_timeout;
	uint8_t vox;
	uint16_t vox_tail;
	uint8_t tx_timeout;
	uint8_t key_tones;
	uint8_t power_save;
	uint8_t bluetooth;
	uint8_t key_lock;
	uint8_t rf_gain;
	uint8_t ste;
	uint8_t scan_resume;
	uint8_t tone_monitor;
	uint16_t repeater_tone; /* 0.1 Hz CTCSS units */
	char intro_line1[32];
	char intro_line2[32];

	/* TYT general settings @ 0x002040 */
	uint8_t tx_mode; /* 0–3 */
	uint8_t disable_all_leds;
	uint8_t talk_permit_digital;
	uint8_t talk_permit_analog;
	uint8_t disable_all_tones;
	uint8_t save_preamble;
	uint8_t intro_picture;
	uint8_t voice_announce;
	uint8_t mode_select_a; /* 0=VFO, 1=MR */
	uint8_t mode_select_b;
	uint16_t tx_preamble_ms;
	uint16_t group_hang_ms;
	uint16_t private_hang_ms;
	uint16_t low_battery_s;
	uint16_t call_alert_s; /* 0 = continuous */
	uint8_t lone_worker_resp_min;
	uint8_t lone_worker_remind_s;
	uint16_t scan_hang_digital_ms;
	uint16_t scan_hang_analog_ms;
	uint8_t keypad_lock_manual;
	uint8_t keypad_lock_time_s;
	uint8_t channel_mode;
	uint32_t power_on_password;
	uint8_t radio_prog_pw_enabled;
	uint32_t radio_prog_password;
	char pc_prog_password[9];
	int8_t timezone_hours; /* UTC offset hours, -12..+14 */
	uint8_t private_call_match;
	uint8_t group_call_match;
	uint16_t channel_hang_ms;
	uint8_t public_zone;
	uint8_t edit_radio_id;
	uint32_t extra_dmr_id[3];
	/* TYT boot selection @ 0x02f000 (1-based). 0 = unset/leave. */
	uint8_t boot_zone; /* zone number */
	uint8_t boot_channel_a; /* index within zone Channel A list */
	uint8_t boot_channel_b; /* index within zone Channel B list */

	/* TYT menu visibility @ 0x0020f0 (qdmr MenuSettingsElement) */
	uint8_t menu_hang_s; /* 0 = infinite */
	uint8_t menu_text_message;
	uint8_t menu_call_alert;
	uint8_t menu_contact_edit;
	uint8_t menu_manual_dial;
	uint8_t menu_radio_check;
	uint8_t menu_remote_monitor;
	uint8_t menu_radio_enable;
	uint8_t menu_radio_disable;
	uint8_t menu_scan;
	uint8_t menu_scan_edit;
	uint8_t menu_call_log_missed;
	uint8_t menu_call_log_answered;
	uint8_t menu_call_log_outgoing;
	uint8_t menu_talkaround;
	uint8_t menu_alert_tone;
	uint8_t menu_power;
	uint8_t menu_backlight;
	uint8_t menu_boot_screen;
	uint8_t menu_keypad_lock;
	uint8_t menu_led;
	uint8_t menu_squelch;
	uint8_t menu_vox;
	uint8_t menu_password;
	uint8_t menu_display_mode;
	uint8_t menu_radio_prog; /* show; image bit is inverted */
	/* UV380/UV390 / MD-2017 extras (same menu block) */
	uint8_t menu_gps; /* show; image bit inverted */
	uint8_t menu_recording;
	uint8_t menu_group_call_match;
	uint8_t menu_private_call_match;
	uint8_t menu_hangtime_item;
	uint8_t menu_tx_mode;
	uint8_t menu_zone_settings;
	uint8_t menu_new_zone;
	uint8_t menu_edit_zone;
	uint8_t menu_new_scan_list;

	/* TYT side buttons @ 0x002100 (qdmr ButtonAction codes) */
	uint8_t side_btn1_short;
	uint8_t side_btn1_long;
	uint8_t side_btn2_short;
	uint8_t side_btn2_long;
	uint16_t long_press_ms;

	/* TYT one-touch @ 0x002114 (6 × 4 bytes in button block) */
#define CPS_TYT_ONETOUCH 6
	struct {
		uint8_t type; /* 0=Disabled, 1=Digital, 2=Analog */
		uint8_t action; /* 0=Call, 1=Message, 8–11=DTMF1–4 */
		uint8_t message; /* 0=none, else 1-based message index */
		uint16_t contact; /* 0=none, else 1-based contact index */
	} onetouch[CPS_TYT_ONETOUCH];

	/* nicFW extras (ignored by other backends) */
	uint8_t ptt_mode;
	uint8_t batt_style;
	uint8_t sbar_style;
	uint8_t af_filters;
	uint8_t dimmer;
	uint8_t noise_gate;
	uint8_t auto_floor;
	uint8_t lcd_inverted;
	uint8_t pin_action;
	uint8_t dual_watch_delay;
	uint8_t sbar_always_on;
	uint8_t tx_mod_meter;
	uint8_t breathe;
	uint16_t rx_split; /* Hz */
	uint16_t tx_split; /* Hz */
	uint8_t tx_deviation;
	uint16_t scan_range; /* Hz */
	uint16_t scan_persist;
	uint8_t ultra_scan;
	uint8_t gamma;
	uint16_t pin;
	uint8_t scan_update;
#define CPS_NF_GROUP_LABELS 16
#define CPS_NF_GROUP_LABEL_LEN 6
	char group_label[CPS_NF_GROUP_LABELS][CPS_NF_GROUP_LABEL_LEN];
	uint8_t have_group_labels; /* 1 when group_label[] is valid */
	/* nicFW VFO A/B state (settings block) */
	struct {
		uint8_t group; /* 0 = channel mode, 1–15 = group */
		uint8_t last_group;
		uint8_t mode; /* 0 = VFO, 1 = Channel/Group */
		uint8_t group_mode_channels[16];
	} vfo_state[2];
	uint8_t have_vfo_state;
	/* nicFW PA / xtal calibration (separate EEPROM region) */
	int8_t cal_xtal671;
	uint8_t cal_max_power_watts_uhf; /* 0.1 W units */
	uint8_t cal_max_power_setting_uhf;
	uint8_t cal_max_power_watts_vhf;
	uint8_t cal_max_power_setting_vhf;
	uint8_t have_calibration;
	/* nicFW leftover scalars */
	uint8_t dtmf_dev;
	uint8_t dtmf_speed;
	uint8_t asl;
	uint8_t disable_fmt;
	uint8_t if_freq;
	uint8_t locked_vfo;
	uint8_t sub_tone_deviation;
	uint8_t sq_noise_lev;
};

struct cps_band_plan {
	int index;
	uint32_t start_hz;
	uint32_t end_hz;
	uint8_t max_power;
	uint8_t tx_allowed;
	uint8_t wrap;
	uint8_t modulation;
	uint8_t bandwidth;
	int empty;
};

/* nicFW VFO scan presets (other backends leave hooks NULL). */
struct cps_scan_preset {
	int index;
	uint32_t start_hz;
	uint16_t range_10khz; /* end = start + range * 10 kHz */
	uint32_t step_hz;
	uint8_t resume;
	uint8_t persist;
	uint8_t modulation;
	uint8_t ultrascan;
	char label[10];
	int empty;
};

struct cps_contact {
	int number; /* 1-based */
	char name[32];
	uint32_t id;
	int type; /* 0 private, 1 group, 2 all */
	/* OpenRTX: 0/2 = DMR, 3 = M17 (matches ORX_MODE_*). Other backends leave 0. */
	int mode;
	/* OpenRTX M17 destination callsign (base-40); empty when mode is DMR. */
	char callsign[12];
};

struct cps_radio_id {
	int number; /* 1-based slot */
	char name[32];
	uint32_t id; /* DMR radio ID */
};

#define CPS_MAX_ZONE_CHANNELS 250

struct cps_zone {
	int number; /* 1-based */
	char name[32];
	int nchannels;
	/* 1-based channel numbers (membership); valid for get/put and list.
	 * For dual-list radios (TYT zone-ext), this is the A bank. */
	int channels[CPS_MAX_ZONE_CHANNELS];
	/* TYT B bank (1-based). Unused backends leave nchannels_b at 0. */
	int nchannels_b;
	int channels_b[CPS_MAX_ZONE_CHANNELS];
	/* Selected/home channel for VFO A and B (1-based). 0 = unset.
	 * AnyTone: zone_a_channel / zone_b_channel tables. */
	int channel_a;
	int channel_b;
};

#define CPS_MAX_SCAN_MEMBERS 50

struct cps_scan_list {
	int number; /* 1-based */
	char name[32];
	int nmembers;
	/* 1-based channel numbers */
	int members[CPS_MAX_SCAN_MEMBERS];
};

#define CPS_MAX_RXG_MEMBERS 64

struct cps_rx_group {
	int number; /* 1-based */
	char name[32];
	int nmembers;
	/* 1-based contact numbers */
	int members[CPS_MAX_RXG_MEMBERS];
};

struct cps_session {
	const struct cps_backend *backend;
	int fd;
	void *priv;
};

typedef void (*cps_progress_fn)(unsigned long done, unsigned long total,
				const char *msg, void *ud);

/* Options for write_callsign_db (all fields optional / zero = default). */
struct cps_callsign_db_opts {
	size_t limit; /* 0 = device max */
	uint32_t near_id; /* 0 = no near-sort; else keep nearest then clip */
	const char *country; /* NULL/"" = all; else filter (see cps_userdb) */
};

struct cps_backend {
	const char *id;
	const char *display_name;
	uint32_t capabilities;

	int (*probe)(char *dev_out, size_t dev_out_sz);
	int (*open)(struct cps_session **out, const char *device);
	void (*close)(struct cps_session *s);
	/* Attach/replace serial link without wiping the loaded image. */
	int (*connect)(struct cps_session *s, const char *device);
	int (*identify)(struct cps_session *s, struct cps_identity *id);
	int (*read_all)(struct cps_session *s, cps_progress_fn cb, void *ud);
	int (*write_all)(struct cps_session *s, cps_progress_fn cb, void *ud);
	/* Optional partial I/O; NULL → use read_all / write_all (full image). */
	int (*read_parts)(struct cps_session *s, uint32_t io_mask,
			  cps_progress_fn cb, void *ud);
	int (*write_parts)(struct cps_session *s, uint32_t io_mask,
			   cps_progress_fn cb, void *ud);
	int (*import_file)(struct cps_session *s, const char *path);
	int (*export_file)(struct cps_session *s, const char *path);
	int (*write_allowed)(struct cps_session *s, char *err, size_t err_sz);
	/* Optional editor hooks (NULL if unsupported). */
	int (*list_channels)(struct cps_session *s, struct cps_channel *out,
			     size_t cap);
	int (*get_channel)(struct cps_session *s, int number,
			   struct cps_channel *out);
	int (*put_channel)(struct cps_session *s, const struct cps_channel *in);
	int (*get_settings)(struct cps_session *s, struct cps_settings *out);
	int (*put_settings)(struct cps_session *s, const struct cps_settings *in);
	int (*list_band_plans)(struct cps_session *s, struct cps_band_plan *out,
			       size_t cap);
	int (*put_band_plan)(struct cps_session *s, const struct cps_band_plan *in);
	int (*list_scan_presets)(struct cps_session *s, struct cps_scan_preset *out,
				 size_t cap);
	int (*put_scan_preset)(struct cps_session *s, const struct cps_scan_preset *in);
	int (*list_contacts)(struct cps_session *s, struct cps_contact *out,
			     size_t cap);
	int (*put_contact)(struct cps_session *s, const struct cps_contact *in);
	int (*list_zones)(struct cps_session *s, struct cps_zone *out, size_t cap);
	int (*get_zone)(struct cps_session *s, int number, struct cps_zone *out);
	int (*put_zone)(struct cps_session *s, const struct cps_zone *in);
	int (*list_radio_ids)(struct cps_session *s, struct cps_radio_id *out,
			       size_t cap);
	int (*put_radio_id)(struct cps_session *s, const struct cps_radio_id *in);
	int (*list_scan_lists)(struct cps_session *s, struct cps_scan_list *out,
				size_t cap);
	int (*put_scan_list)(struct cps_session *s, const struct cps_scan_list *in);
	int (*list_rx_groups)(struct cps_session *s, struct cps_rx_group *out,
			       size_t cap);
	int (*put_rx_group)(struct cps_session *s, const struct cps_rx_group *in);
	/* Optional settings blob (AnyTone schema JSON object string). */
	int (*get_optional_json)(struct cps_session *s, char **json_out);
	int (*put_optional_json)(struct cps_session *s, const char *json);
	/* Optional callsign / user DB upload (radioid.net users.json encoded). */
	int (*write_callsign_db)(struct cps_session *s, const char *users_json_path,
				 const struct cps_callsign_db_opts *opts,
				 cps_progress_fn cb, void *ud);
};

/* NULL-terminated list of registered backends. */
const struct cps_backend *const *cps_backends(void);
const struct cps_backend *cps_backend_find(const char *id);

/* Auto-pick first backend whose probe succeeds. */
const struct cps_backend *cps_backend_autodetect(char *dev_out, size_t dev_out_sz);

#ifdef __cplusplus
}
#endif

#endif /* CPS_BACKEND_H */
