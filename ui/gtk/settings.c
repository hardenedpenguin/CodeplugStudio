#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	AppState *st;
	/* Shared / nicFW */
	AdwEntryRow *intro_line1;
	AdwEntryRow *intro_line2;
	AdwSpinRow *squelch;
	AdwSwitchRow *dual_watch;
	AdwComboRow *active_vfo;
	AdwComboRow *step;
	AdwSpinRow *mic_gain;
	AdwSpinRow *lcd_brightness;
	AdwSpinRow *lcd_timeout;
	AdwComboRow *backlight; /* TYT: Always/5/10/15 */
	AdwSpinRow *vox;
	AdwSpinRow *vox_tail;
	AdwSpinRow *tx_timeout;
	AdwSwitchRow *key_tones;
	AdwSwitchRow *power_save;
	AdwSwitchRow *bluetooth;
	AdwSwitchRow *key_lock;
	AdwSpinRow *rf_gain;
	AdwSwitchRow *ste;
	AdwComboRow *scan_resume;
	AdwComboRow *tone_monitor;
	AdwEntryRow *repeater_tone;
	/* nicFW extras */
	AdwSpinRow *ptt_mode;
	AdwSpinRow *batt_style;
	AdwSpinRow *sbar_style;
	AdwSpinRow *af_filters;
	AdwSpinRow *dimmer;
	AdwSpinRow *noise_gate;
	AdwSwitchRow *auto_floor;
	AdwSwitchRow *lcd_inverted;
	AdwSpinRow *pin_action;
	AdwSpinRow *dual_watch_delay;
	AdwSwitchRow *sbar_always_on;
	AdwSwitchRow *tx_mod_meter;
	AdwSwitchRow *breathe;
	AdwSpinRow *rx_split;
	AdwSpinRow *tx_split;
	AdwSpinRow *tx_deviation;
	AdwSpinRow *scan_range;
	AdwSpinRow *scan_persist;
	AdwSpinRow *ultra_scan;
	AdwSpinRow *gamma;
	AdwSpinRow *pin;
	AdwSwitchRow *scan_update;
	AdwEntryRow *group_label[CPS_NF_GROUP_LABELS];
	AdwSpinRow *dtmf_dev;
	AdwSpinRow *dtmf_speed;
	AdwSpinRow *asl;
	AdwSwitchRow *disable_fmt;
	AdwSpinRow *if_freq;
	AdwSwitchRow *locked_vfo;
	AdwSpinRow *sub_tone_deviation;
	AdwSpinRow *sq_noise_lev;
	AdwComboRow *vfo_mode[2];
	AdwSpinRow *vfo_group[2];
	AdwSpinRow *vfo_last_group[2];
	AdwEntryRow *vfo_group_channels[2];
	AdwSpinRow *cal_xtal671;
	AdwSpinRow *cal_pwr_watts_uhf;
	AdwSpinRow *cal_pwr_set_uhf;
	AdwSpinRow *cal_pwr_watts_vhf;
	AdwSpinRow *cal_pwr_set_vhf;
	/* TYT extended */
	AdwComboRow *tx_mode;
	AdwSwitchRow *disable_all_leds;
	AdwSwitchRow *talk_permit_digital;
	AdwSwitchRow *talk_permit_analog;
	AdwSwitchRow *disable_all_tones;
	AdwSwitchRow *save_preamble;
	AdwSwitchRow *intro_picture;
	AdwSwitchRow *voice_announce;
	AdwComboRow *mode_select_a;
	AdwComboRow *mode_select_b;
	AdwSpinRow *tx_preamble_ms;
	AdwSpinRow *group_hang_ms;
	AdwSpinRow *private_hang_ms;
	AdwSpinRow *low_battery_s;
	AdwSpinRow *call_alert_s;
	AdwSpinRow *lone_worker_resp_min;
	AdwSpinRow *lone_worker_remind_s;
	AdwSpinRow *scan_hang_digital_ms;
	AdwSpinRow *scan_hang_analog_ms;
	AdwComboRow *keypad_lock_time;
	AdwSwitchRow *channel_mode;
	AdwEntryRow *power_on_password;
	AdwSwitchRow *radio_prog_pw_enabled;
	AdwEntryRow *radio_prog_password;
	AdwEntryRow *pc_prog_password;
	AdwSpinRow *timezone_hours;
	AdwSwitchRow *private_call_match;
	AdwSwitchRow *group_call_match;
	AdwSpinRow *channel_hang_ms;
	AdwSwitchRow *public_zone;
	AdwSwitchRow *edit_radio_id;
	AdwEntryRow *extra_dmr_id[3];
	AdwSpinRow *boot_zone;
	AdwSpinRow *boot_channel_a;
	AdwSpinRow *boot_channel_b;
	/* TYT menu / buttons */
	AdwSpinRow *menu_hang_s;
	AdwSwitchRow *menu_text_message;
	AdwSwitchRow *menu_call_alert;
	AdwSwitchRow *menu_contact_edit;
	AdwSwitchRow *menu_manual_dial;
	AdwSwitchRow *menu_radio_check;
	AdwSwitchRow *menu_remote_monitor;
	AdwSwitchRow *menu_radio_enable;
	AdwSwitchRow *menu_radio_disable;
	AdwSwitchRow *menu_scan;
	AdwSwitchRow *menu_scan_edit;
	AdwSwitchRow *menu_call_log_missed;
	AdwSwitchRow *menu_call_log_answered;
	AdwSwitchRow *menu_call_log_outgoing;
	AdwSwitchRow *menu_talkaround;
	AdwSwitchRow *menu_alert_tone;
	AdwSwitchRow *menu_power;
	AdwSwitchRow *menu_backlight;
	AdwSwitchRow *menu_boot_screen;
	AdwSwitchRow *menu_keypad_lock;
	AdwSwitchRow *menu_led;
	AdwSwitchRow *menu_squelch;
	AdwSwitchRow *menu_vox;
	AdwSwitchRow *menu_password;
	AdwSwitchRow *menu_display_mode;
	AdwSwitchRow *menu_radio_prog;
	AdwSwitchRow *menu_gps;
	AdwSwitchRow *menu_recording;
	AdwSwitchRow *menu_group_call_match;
	AdwSwitchRow *menu_private_call_match;
	AdwSwitchRow *menu_hangtime_item;
	AdwSwitchRow *menu_tx_mode;
	AdwSwitchRow *menu_zone_settings;
	AdwSwitchRow *menu_new_zone;
	AdwSwitchRow *menu_edit_zone;
	AdwSwitchRow *menu_new_scan_list;
	AdwComboRow *side_btn1_short;
	AdwComboRow *side_btn1_long;
	AdwComboRow *side_btn2_short;
	AdwComboRow *side_btn2_long;
	AdwSpinRow *long_press_ms;
	AdwComboRow *ot_type[CPS_TYT_ONETOUCH];
	AdwComboRow *ot_action[CPS_TYT_ONETOUCH];
	AdwSpinRow *ot_contact[CPS_TYT_ONETOUCH];
	AdwSpinRow *ot_message[CPS_TYT_ONETOUCH];
} SettingsForm;

/* One-touch action codes → combo index (and reverse). */
static const uint8_t OT_ACTION_CODES[] = { 0, 1, 8, 9, 10, 11 };

static guint ot_action_index(uint8_t code)
{
	for (guint i = 0; i < G_N_ELEMENTS(OT_ACTION_CODES); i++) {
		if (OT_ACTION_CODES[i] == code)
			return i;
	}
	return 0;
}

static uint8_t ot_action_code(guint index)
{
	if (index >= G_N_ELEMENTS(OT_ACTION_CODES))
		return 0;
	return OT_ACTION_CODES[index];
}

static const guint STEP_HZ[] = { 1250, 2500, 5000, 6250, 12500, 25000, 50000 };

static guint step_index(uint16_t hz)
{
	for (guint i = 0; i < G_N_ELEMENTS(STEP_HZ); i++) {
		if (STEP_HZ[i] == hz)
			return i;
	}
	return 4;
}

static AdwPreferencesGroup *group_new(AdwPreferencesPage *page, const char *title,
				      const char *desc)
{
	AdwPreferencesGroup *g = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
	if (title)
		adw_preferences_group_set_title(g, title);
	if (desc)
		adw_preferences_group_set_description(g, desc);
	adw_preferences_page_add(page, g);
	return g;
}

static AdwSpinRow *spin_row(AdwPreferencesGroup *g, const char *title, double val,
			    double lo, double hi)
{
	AdwSpinRow *row = ADW_SPIN_ROW(adw_spin_row_new_with_range(lo, hi, 1));
	adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
	adw_spin_row_set_value(row, val);
	adw_preferences_group_add(g, GTK_WIDGET(row));
	return row;
}

static AdwSwitchRow *switch_row(AdwPreferencesGroup *g, const char *title, gboolean on)
{
	AdwSwitchRow *row = ADW_SWITCH_ROW(adw_switch_row_new());
	adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
	adw_switch_row_set_active(row, on);
	adw_preferences_group_add(g, GTK_WIDGET(row));
	return row;
}

static AdwEntryRow *entry_row(AdwPreferencesGroup *g, const char *title, const char *text,
			      int max_len)
{
	AdwEntryRow *row = ADW_ENTRY_ROW(adw_entry_row_new());
	adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
	gtk_editable_set_text(GTK_EDITABLE(row), text ? text : "");
#if ADW_CHECK_VERSION(1, 6, 0)
	if (max_len > 0)
		adw_entry_row_set_max_length(row, max_len);
#else
	(void)max_len;
#endif
	adw_preferences_group_add(g, GTK_WIDGET(row));
	return row;
}

static AdwComboRow *combo_row(AdwPreferencesGroup *g, const char *title,
			      const char *const *labels, guint selected)
{
	AdwComboRow *row = ADW_COMBO_ROW(adw_combo_row_new());
	GtkStringList *model = gtk_string_list_new(labels);
	guint n = 0;

	while (labels[n])
		n++;
	adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
	adw_combo_row_set_model(row, G_LIST_MODEL(model));
	adw_combo_row_set_selected(row, selected < n ? selected : 0);
	adw_preferences_group_add(g, GTK_WIDGET(row));
	return row;
}

/* qdmr TyTButtonSettings::ButtonAction codes (stock UV380 set). */
static const struct {
	uint8_t code;
	const char *label;
} TYT_BTN_ACTIONS[] = {
	{ 0, "Disabled" },
	{ 1, "Toggle all alert tones" },
	{ 2, "Emergency on" },
	{ 3, "Emergency off" },
	{ 4, "Power select" },
	{ 5, "Monitor toggle" },
	{ 6, "Nuisance delete" },
	{ 7, "One-touch 1" },
	{ 8, "One-touch 2" },
	{ 9, "One-touch 3" },
	{ 10, "One-touch 4" },
	{ 11, "One-touch 5" },
	{ 12, "One-touch 6" },
	{ 13, "Repeater / talkaround" },
	{ 14, "Scan toggle" },
	{ 21, "Squelch toggle" },
	{ 22, "Privacy toggle" },
	{ 23, "VOX toggle" },
	{ 24, "Zone up" },
	{ 26, "Battery indicator" },
	{ 30, "Manual dial (private)" },
	{ 31, "Lone worker toggle" },
	{ 34, "Record toggle" },
	{ 35, "Record playback" },
	{ 36, "Record delete all" },
	{ 38, "1750 Hz tone" },
	{ 47, "Switch A/B" },
	{ 55, "Zone down" },
};

static guint tyt_btn_index(uint8_t code)
{
	for (guint i = 0; i < G_N_ELEMENTS(TYT_BTN_ACTIONS); i++) {
		if (TYT_BTN_ACTIONS[i].code == code)
			return i;
	}
	return 0;
}

static uint8_t tyt_btn_code(guint index)
{
	if (index >= G_N_ELEMENTS(TYT_BTN_ACTIONS))
		return 0;
	return TYT_BTN_ACTIONS[index].code;
}

static AdwComboRow *tyt_btn_combo(AdwPreferencesGroup *g, const char *title,
				  uint8_t code)
{
	const char *labels[G_N_ELEMENTS(TYT_BTN_ACTIONS) + 1];
	guint i;

	for (i = 0; i < G_N_ELEMENTS(TYT_BTN_ACTIONS); i++)
		labels[i] = TYT_BTN_ACTIONS[i].label;
	labels[i] = NULL;
	return combo_row(g, title, labels, tyt_btn_index(code));
}

static uint32_t parse_u32(const char *t)
{
	unsigned long v = 0;
	if (!t || !*t)
		return 0;
	v = strtoul(t, NULL, 10);
	if (v > 99999999ul)
		v = 99999999ul;
	return (uint32_t)v;
}

static guint backlight_index(uint8_t sec)
{
	if (sec >= 15)
		return 3;
	if (sec >= 10)
		return 2;
	if (sec >= 5)
		return 1;
	return 0;
}

static uint8_t backlight_seconds(guint idx)
{
	static const uint8_t map[] = { 0, 5, 10, 15 };
	return idx < G_N_ELEMENTS(map) ? map[idx] : 0;
}

static guint keypad_lock_index(const struct cps_settings *s)
{
	if (s->keypad_lock_manual)
		return 0;
	if (s->keypad_lock_time_s >= 15)
		return 3;
	if (s->keypad_lock_time_s >= 10)
		return 2;
	return 1;
}

static void apply_keypad_lock(SettingsForm *form, struct cps_settings *s)
{
	guint idx = adw_combo_row_get_selected(form->keypad_lock_time);
	if (idx == 0) {
		s->keypad_lock_manual = 1;
		s->keypad_lock_time_s = 0;
	} else {
		s->keypad_lock_manual = 0;
		s->keypad_lock_time_s = backlight_seconds(idx);
	}
}

static void on_settings_apply(GtkButton *btn, gpointer data)
{
	SettingsForm *form = data;
	AppState *st = form->st;
	struct cps_settings s;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->put_settings)
		return;
	if (st->session->backend->get_settings(st->session, &s) != 0)
		return;

	if (form->intro_line1) {
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->intro_line1));
		snprintf(s.intro_line1, sizeof(s.intro_line1), "%s", t ? t : "");
	}
	if (form->intro_line2) {
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->intro_line2));
		snprintf(s.intro_line2, sizeof(s.intro_line2), "%s", t ? t : "");
	}
	if (form->squelch)
		s.squelch = (uint8_t)adw_spin_row_get_value(form->squelch);
	if (form->dual_watch)
		s.dual_watch = adw_switch_row_get_active(form->dual_watch) ? 1 : 0;
	if (form->active_vfo)
		s.active_vfo = (uint8_t)adw_combo_row_get_selected(form->active_vfo);
	if (form->step)
		s.step_hz = (uint16_t)STEP_HZ[adw_combo_row_get_selected(form->step)];
	if (form->mic_gain)
		s.mic_gain = (uint8_t)adw_spin_row_get_value(form->mic_gain);
	if (form->lcd_brightness)
		s.lcd_brightness = (uint8_t)adw_spin_row_get_value(form->lcd_brightness);
	if (form->backlight)
		s.lcd_timeout = backlight_seconds(adw_combo_row_get_selected(form->backlight));
	else if (form->lcd_timeout)
		s.lcd_timeout = (uint8_t)adw_spin_row_get_value(form->lcd_timeout);
	if (form->vox)
		s.vox = (uint8_t)adw_spin_row_get_value(form->vox);
	if (form->vox_tail)
		s.vox_tail = (uint16_t)adw_spin_row_get_value(form->vox_tail);
	if (form->tx_timeout)
		s.tx_timeout = (uint8_t)adw_spin_row_get_value(form->tx_timeout);
	if (form->key_tones)
		s.key_tones = adw_switch_row_get_active(form->key_tones) ? 1 : 0;
	if (form->power_save)
		s.power_save = adw_switch_row_get_active(form->power_save) ? 1 : 0;
	if (form->bluetooth)
		s.bluetooth = adw_switch_row_get_active(form->bluetooth) ? 1 : 0;
	if (form->key_lock)
		s.key_lock = adw_switch_row_get_active(form->key_lock) ? 1 : 0;
	if (form->rf_gain)
		s.rf_gain = (uint8_t)adw_spin_row_get_value(form->rf_gain);
	if (form->ste)
		s.ste = adw_switch_row_get_active(form->ste) ? 1 : 0;
	if (form->scan_resume)
		s.scan_resume = (uint8_t)adw_combo_row_get_selected(form->scan_resume);
	if (form->tone_monitor)
		s.tone_monitor = (uint8_t)adw_combo_row_get_selected(form->tone_monitor);
	if (form->repeater_tone) {
		unsigned whole = 0, frac = 0;
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->repeater_tone));
		if (sscanf(t, "%u.%u", &whole, &frac) == 2)
			s.repeater_tone = (uint16_t)(whole * 10u + frac % 10u);
		else if (sscanf(t, "%u", &whole) == 1)
			s.repeater_tone = (uint16_t)whole;
		else
			s.repeater_tone = 0;
	}
	if (form->ptt_mode)
		s.ptt_mode = (uint8_t)adw_spin_row_get_value(form->ptt_mode);
	if (form->batt_style)
		s.batt_style = (uint8_t)adw_spin_row_get_value(form->batt_style);
	if (form->sbar_style)
		s.sbar_style = (uint8_t)adw_spin_row_get_value(form->sbar_style);
	if (form->af_filters)
		s.af_filters = (uint8_t)adw_spin_row_get_value(form->af_filters);
	if (form->dimmer)
		s.dimmer = (uint8_t)adw_spin_row_get_value(form->dimmer);
	if (form->noise_gate)
		s.noise_gate = (uint8_t)adw_spin_row_get_value(form->noise_gate);
	if (form->auto_floor)
		s.auto_floor = adw_switch_row_get_active(form->auto_floor) ? 1 : 0;
	if (form->lcd_inverted)
		s.lcd_inverted = adw_switch_row_get_active(form->lcd_inverted) ? 1 : 0;
	if (form->pin_action)
		s.pin_action = (uint8_t)adw_spin_row_get_value(form->pin_action);
	if (form->dual_watch_delay)
		s.dual_watch_delay = (uint8_t)adw_spin_row_get_value(form->dual_watch_delay);
	if (form->sbar_always_on)
		s.sbar_always_on = adw_switch_row_get_active(form->sbar_always_on) ? 1 : 0;
	if (form->tx_mod_meter)
		s.tx_mod_meter = adw_switch_row_get_active(form->tx_mod_meter) ? 1 : 0;
	if (form->breathe)
		s.breathe = adw_switch_row_get_active(form->breathe) ? 1 : 0;
	if (form->rx_split)
		s.rx_split = (uint16_t)adw_spin_row_get_value(form->rx_split);
	if (form->tx_split)
		s.tx_split = (uint16_t)adw_spin_row_get_value(form->tx_split);
	if (form->tx_deviation)
		s.tx_deviation = (uint8_t)adw_spin_row_get_value(form->tx_deviation);
	if (form->scan_range)
		s.scan_range = (uint16_t)adw_spin_row_get_value(form->scan_range);
	if (form->scan_persist)
		s.scan_persist = (uint16_t)adw_spin_row_get_value(form->scan_persist);
	if (form->ultra_scan)
		s.ultra_scan = (uint8_t)adw_spin_row_get_value(form->ultra_scan);
	if (form->gamma)
		s.gamma = (uint8_t)adw_spin_row_get_value(form->gamma);
	if (form->pin)
		s.pin = (uint16_t)adw_spin_row_get_value(form->pin);
	if (form->scan_update)
		s.scan_update = adw_switch_row_get_active(form->scan_update) ? 1 : 0;
	if (form->group_label[0]) {
		s.have_group_labels = 1;
		for (int i = 0; i < CPS_NF_GROUP_LABELS; i++) {
			const char *t = form->group_label[i]
						? gtk_editable_get_text(GTK_EDITABLE(
							  form->group_label[i]))
						: "";
			snprintf(s.group_label[i], sizeof(s.group_label[i]), "%s",
				 t ? t : "");
		}
	}
	if (form->dtmf_dev)
		s.dtmf_dev = (uint8_t)adw_spin_row_get_value(form->dtmf_dev);
	if (form->dtmf_speed)
		s.dtmf_speed = (uint8_t)adw_spin_row_get_value(form->dtmf_speed);
	if (form->asl)
		s.asl = (uint8_t)adw_spin_row_get_value(form->asl);
	if (form->disable_fmt)
		s.disable_fmt = adw_switch_row_get_active(form->disable_fmt) ? 1 : 0;
	if (form->if_freq)
		s.if_freq = (uint8_t)adw_spin_row_get_value(form->if_freq);
	if (form->locked_vfo)
		s.locked_vfo = adw_switch_row_get_active(form->locked_vfo) ? 1 : 0;
	if (form->sub_tone_deviation)
		s.sub_tone_deviation = (uint8_t)adw_spin_row_get_value(form->sub_tone_deviation);
	if (form->sq_noise_lev)
		s.sq_noise_lev = (uint8_t)adw_spin_row_get_value(form->sq_noise_lev);
	if (form->vfo_mode[0]) {
		s.have_vfo_state = 1;
		for (int v = 0; v < 2; v++) {
			s.vfo_state[v].mode =
				(uint8_t)adw_combo_row_get_selected(form->vfo_mode[v]);
			s.vfo_state[v].group =
				(uint8_t)adw_spin_row_get_value(form->vfo_group[v]);
			s.vfo_state[v].last_group =
				(uint8_t)adw_spin_row_get_value(form->vfo_last_group[v]);
			if (form->vfo_group_channels[v]) {
				const char *t = gtk_editable_get_text(
					GTK_EDITABLE(form->vfo_group_channels[v]));
				unsigned vals[16] = { 0 };
				int n = 0;
				if (t) {
					const char *p = t;
					while (n < 16 && *p) {
						unsigned u = 0;
						int consumed = 0;
						if (sscanf(p, "%u%n", &u, &consumed) != 1)
							break;
						vals[n++] = u & 0xffu;
						p += consumed;
						while (*p == ',' || *p == ' ' || *p == '\t')
							p++;
					}
				}
				for (int i = 0; i < 16; i++)
					s.vfo_state[v].group_mode_channels[i] =
						(uint8_t)(i < n ? vals[i] : 0);
			}
		}
	}
	if (form->cal_xtal671) {
		s.have_calibration = 1;
		s.cal_xtal671 = (int8_t)adw_spin_row_get_value(form->cal_xtal671);
		s.cal_max_power_watts_uhf =
			(uint8_t)adw_spin_row_get_value(form->cal_pwr_watts_uhf);
		s.cal_max_power_setting_uhf =
			(uint8_t)adw_spin_row_get_value(form->cal_pwr_set_uhf);
		s.cal_max_power_watts_vhf =
			(uint8_t)adw_spin_row_get_value(form->cal_pwr_watts_vhf);
		s.cal_max_power_setting_vhf =
			(uint8_t)adw_spin_row_get_value(form->cal_pwr_set_vhf);
	}

	if (form->tx_mode)
		s.tx_mode = (uint8_t)adw_combo_row_get_selected(form->tx_mode);
	if (form->disable_all_leds)
		s.disable_all_leds = adw_switch_row_get_active(form->disable_all_leds) ? 1 : 0;
	if (form->talk_permit_digital)
		s.talk_permit_digital =
			adw_switch_row_get_active(form->talk_permit_digital) ? 1 : 0;
	if (form->talk_permit_analog)
		s.talk_permit_analog =
			adw_switch_row_get_active(form->talk_permit_analog) ? 1 : 0;
	if (form->disable_all_tones)
		s.disable_all_tones = adw_switch_row_get_active(form->disable_all_tones) ? 1 : 0;
	if (form->save_preamble)
		s.save_preamble = adw_switch_row_get_active(form->save_preamble) ? 1 : 0;
	if (form->intro_picture)
		s.intro_picture = adw_switch_row_get_active(form->intro_picture) ? 1 : 0;
	if (form->voice_announce)
		s.voice_announce = adw_switch_row_get_active(form->voice_announce) ? 1 : 0;
	if (form->mode_select_a)
		s.mode_select_a = (uint8_t)adw_combo_row_get_selected(form->mode_select_a);
	if (form->mode_select_b)
		s.mode_select_b = (uint8_t)adw_combo_row_get_selected(form->mode_select_b);
	if (form->tx_preamble_ms)
		s.tx_preamble_ms = (uint16_t)adw_spin_row_get_value(form->tx_preamble_ms);
	if (form->group_hang_ms)
		s.group_hang_ms = (uint16_t)adw_spin_row_get_value(form->group_hang_ms);
	if (form->private_hang_ms)
		s.private_hang_ms = (uint16_t)adw_spin_row_get_value(form->private_hang_ms);
	if (form->low_battery_s)
		s.low_battery_s = (uint16_t)adw_spin_row_get_value(form->low_battery_s);
	if (form->call_alert_s)
		s.call_alert_s = (uint16_t)adw_spin_row_get_value(form->call_alert_s);
	if (form->lone_worker_resp_min)
		s.lone_worker_resp_min =
			(uint8_t)adw_spin_row_get_value(form->lone_worker_resp_min);
	if (form->lone_worker_remind_s)
		s.lone_worker_remind_s =
			(uint8_t)adw_spin_row_get_value(form->lone_worker_remind_s);
	if (form->scan_hang_digital_ms)
		s.scan_hang_digital_ms =
			(uint16_t)adw_spin_row_get_value(form->scan_hang_digital_ms);
	if (form->scan_hang_analog_ms)
		s.scan_hang_analog_ms =
			(uint16_t)adw_spin_row_get_value(form->scan_hang_analog_ms);
	if (form->keypad_lock_time)
		apply_keypad_lock(form, &s);
	if (form->channel_mode)
		s.channel_mode = adw_switch_row_get_active(form->channel_mode) ? 1 : 0;
	if (form->power_on_password)
		s.power_on_password =
			parse_u32(gtk_editable_get_text(GTK_EDITABLE(form->power_on_password)));
	if (form->radio_prog_pw_enabled)
		s.radio_prog_pw_enabled =
			adw_switch_row_get_active(form->radio_prog_pw_enabled) ? 1 : 0;
	if (form->radio_prog_password)
		s.radio_prog_password =
			parse_u32(gtk_editable_get_text(GTK_EDITABLE(form->radio_prog_password)));
	if (form->pc_prog_password) {
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->pc_prog_password));
		snprintf(s.pc_prog_password, sizeof(s.pc_prog_password), "%s", t ? t : "");
	}
	if (form->timezone_hours)
		s.timezone_hours = (int8_t)adw_spin_row_get_value(form->timezone_hours);
	if (form->private_call_match)
		s.private_call_match =
			adw_switch_row_get_active(form->private_call_match) ? 1 : 0;
	if (form->group_call_match)
		s.group_call_match = adw_switch_row_get_active(form->group_call_match) ? 1 : 0;
	if (form->channel_hang_ms)
		s.channel_hang_ms = (uint16_t)adw_spin_row_get_value(form->channel_hang_ms);
	if (form->public_zone)
		s.public_zone = adw_switch_row_get_active(form->public_zone) ? 1 : 0;
	if (form->edit_radio_id)
		s.edit_radio_id = adw_switch_row_get_active(form->edit_radio_id) ? 1 : 0;
	for (int i = 0; i < 3; i++) {
		if (form->extra_dmr_id[i])
			s.extra_dmr_id[i] = parse_u32(
				gtk_editable_get_text(GTK_EDITABLE(form->extra_dmr_id[i])));
	}
	if (form->boot_zone)
		s.boot_zone = (uint8_t)adw_spin_row_get_value(form->boot_zone);
	if (form->boot_channel_a)
		s.boot_channel_a = (uint8_t)adw_spin_row_get_value(form->boot_channel_a);
	if (form->boot_channel_b)
		s.boot_channel_b = (uint8_t)adw_spin_row_get_value(form->boot_channel_b);

	if (form->side_btn1_short)
		s.side_btn1_short =
			tyt_btn_code(adw_combo_row_get_selected(form->side_btn1_short));
	if (form->side_btn1_long)
		s.side_btn1_long =
			tyt_btn_code(adw_combo_row_get_selected(form->side_btn1_long));
	if (form->side_btn2_short)
		s.side_btn2_short =
			tyt_btn_code(adw_combo_row_get_selected(form->side_btn2_short));
	if (form->side_btn2_long)
		s.side_btn2_long =
			tyt_btn_code(adw_combo_row_get_selected(form->side_btn2_long));
	if (form->long_press_ms)
		s.long_press_ms = (uint16_t)adw_spin_row_get_value(form->long_press_ms);
	for (int i = 0; i < CPS_TYT_ONETOUCH; i++) {
		if (form->ot_type[i])
			s.onetouch[i].type =
				(uint8_t)adw_combo_row_get_selected(form->ot_type[i]);
		if (form->ot_action[i])
			s.onetouch[i].action = ot_action_code(
				adw_combo_row_get_selected(form->ot_action[i]));
		if (form->ot_contact[i])
			s.onetouch[i].contact =
				(uint16_t)adw_spin_row_get_value(form->ot_contact[i]);
		if (form->ot_message[i])
			s.onetouch[i].message =
				(uint8_t)adw_spin_row_get_value(form->ot_message[i]);
	}
	if (form->menu_hang_s)
		s.menu_hang_s = (uint8_t)adw_spin_row_get_value(form->menu_hang_s);
#define MENU_SW(field)                                                         \
	do {                                                                   \
		if (form->field)                                               \
			s.field = adw_switch_row_get_active(form->field) ? 1 : 0; \
	} while (0)
	MENU_SW(menu_text_message);
	MENU_SW(menu_call_alert);
	MENU_SW(menu_contact_edit);
	MENU_SW(menu_manual_dial);
	MENU_SW(menu_radio_check);
	MENU_SW(menu_remote_monitor);
	MENU_SW(menu_radio_enable);
	MENU_SW(menu_radio_disable);
	MENU_SW(menu_scan);
	MENU_SW(menu_scan_edit);
	MENU_SW(menu_call_log_missed);
	MENU_SW(menu_call_log_answered);
	MENU_SW(menu_call_log_outgoing);
	MENU_SW(menu_talkaround);
	MENU_SW(menu_alert_tone);
	MENU_SW(menu_power);
	MENU_SW(menu_backlight);
	MENU_SW(menu_boot_screen);
	MENU_SW(menu_keypad_lock);
	MENU_SW(menu_led);
	MENU_SW(menu_squelch);
	MENU_SW(menu_vox);
	MENU_SW(menu_password);
	MENU_SW(menu_display_mode);
	MENU_SW(menu_radio_prog);
	MENU_SW(menu_gps);
	MENU_SW(menu_recording);
	MENU_SW(menu_group_call_match);
	MENU_SW(menu_private_call_match);
	MENU_SW(menu_hangtime_item);
	MENU_SW(menu_tx_mode);
	MENU_SW(menu_zone_settings);
	MENU_SW(menu_new_zone);
	MENU_SW(menu_edit_zone);
	MENU_SW(menu_new_scan_list);
#undef MENU_SW

	if (st->session->backend->put_settings(st->session, &s) != 0) {
		cps_gtk_toast(st, "Failed to apply settings");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_toast(st, "Settings applied");
	cps_gtk_set_status(st, "Settings updated");
}

static void build_tyt_page(SettingsForm *form, AdwPreferencesPage *page,
			   const struct cps_settings *s)
{
	AdwPreferencesGroup *g;
	char buf[32];

	g = group_new(page, "Boot screen", "Text shown when the radio powers on");
	form->intro_line1 = entry_row(g, "Intro line 1", s->intro_line1, 10);
	form->intro_line2 = entry_row(g, "Intro line 2", s->intro_line2, 10);
	form->intro_picture = switch_row(g, "Intro picture", s->intro_picture);

	g = group_new(page, "Audio and tones", NULL);
	form->mic_gain = spin_row(g, "Mic gain", s->mic_gain, 0, 6);
	form->vox = spin_row(g, "VOX sensitivity", s->vox ? s->vox : 1, 1, 10);
	form->key_tones = switch_row(g, "Keypad tones", s->key_tones);
	form->ste = switch_row(g, "Channel free tone", s->ste);
	form->talk_permit_digital =
		switch_row(g, "Talk permit (digital)", s->talk_permit_digital);
	form->talk_permit_analog = switch_row(g, "Talk permit (analog)", s->talk_permit_analog);
	form->disable_all_tones = switch_row(g, "Disable all tones", s->disable_all_tones);
	form->voice_announce = switch_row(g, "Channel voice announce", s->voice_announce);
	form->tone_monitor =
		combo_row(g, "Monitor type", (const char *[]){ "Silent", "Open squelch", NULL },
			  s->tone_monitor ? 1 : 0);

	g = group_new(page, "Display and power", NULL);
	form->backlight =
		combo_row(g, "Backlight",
			  (const char *[]){ "Always on", "5 seconds", "10 seconds", "15 seconds",
					    NULL },
			  backlight_index(s->lcd_timeout));
	form->power_save = switch_row(g, "Power save (save-mode RX)", s->power_save);
	form->save_preamble = switch_row(g, "Save preamble", s->save_preamble);
	form->disable_all_leds = switch_row(g, "Disable all LEDs", s->disable_all_leds);
	form->key_lock = switch_row(g, "Password / key lock enable", s->key_lock);
	form->keypad_lock_time =
		combo_row(g, "Keypad auto-lock",
			  (const char *[]){ "Manual", "5 seconds", "10 seconds", "15 seconds",
					    NULL },
			  keypad_lock_index(s));

	g = group_new(page, "Channel / VFO mode", NULL);
	form->mode_select_a =
		combo_row(g, "Mode A", (const char *[]){ "VFO", "Memory (MR)", NULL },
			  s->mode_select_a ? 1 : 0);
	form->mode_select_b =
		combo_row(g, "Mode B", (const char *[]){ "VFO", "Memory (MR)", NULL },
			  s->mode_select_b ? 1 : 0);
	form->tx_mode = combo_row(
		g, "TX mode",
		(const char *[]){ "Last call CH", "Last call + hand CH", "Designed CH",
				  "Designed + hand CH", NULL },
		CLAMP(s->tx_mode, 0, 3));
	form->channel_mode = switch_row(g, "Channel mode menu", s->channel_mode);
	form->public_zone = switch_row(g, "Public zone", s->public_zone);
	form->boot_zone = spin_row(g, "Boot zone #", s->boot_zone ? s->boot_zone : 1, 1, 250);
	form->boot_channel_a =
		spin_row(g, "Boot channel A (index in zone A list)",
			 s->boot_channel_a ? s->boot_channel_a : 1, 1, 64);
	form->boot_channel_b =
		spin_row(g, "Boot channel B (index in zone B list)",
			 s->boot_channel_b ? s->boot_channel_b : 1, 1, 64);

	g = group_new(page, "Timers (ms)", "Hang / preamble / scan times");
	form->tx_preamble_ms = spin_row(g, "TX preamble (ms)", s->tx_preamble_ms, 0, 8640);
	form->group_hang_ms = spin_row(g, "Group call hang (ms)", s->group_hang_ms, 0, 7000);
	form->private_hang_ms =
		spin_row(g, "Private call hang (ms)", s->private_hang_ms, 0, 7000);
	form->channel_hang_ms = spin_row(g, "Channel hang (ms)", s->channel_hang_ms, 0, 25500);
	form->scan_hang_digital_ms =
		spin_row(g, "Scan hang digital (ms)", s->scan_hang_digital_ms, 0, 10000);
	form->scan_hang_analog_ms =
		spin_row(g, "Scan hang analog (ms)", s->scan_hang_analog_ms, 0, 10000);

	g = group_new(page, "Alerts and lone worker", NULL);
	form->low_battery_s = spin_row(g, "Low battery interval (s)", s->low_battery_s, 0, 635);
	form->call_alert_s =
		spin_row(g, "Call alert duration (s, 0=continuous)", s->call_alert_s, 0, 1200);
	form->lone_worker_resp_min =
		spin_row(g, "Lone worker response (min)", s->lone_worker_resp_min, 0, 255);
	form->lone_worker_remind_s =
		spin_row(g, "Lone worker reminder (s)", s->lone_worker_remind_s, 0, 255);

	g = group_new(page, "DMR matching", NULL);
	form->private_call_match = switch_row(g, "Private call match", s->private_call_match);
	form->group_call_match = switch_row(g, "Group call match", s->group_call_match);
	form->edit_radio_id = switch_row(g, "Allow edit radio ID", s->edit_radio_id);
	form->timezone_hours =
		spin_row(g, "Timezone (UTC hours)", s->timezone_hours, -12, 14);

	g = group_new(page, "Extra DMR IDs",
		      "Primary ID is on the Radio IDs tab; these are additional slots");
	for (int i = 0; i < 3; i++) {
		char title[32];
		snprintf(title, sizeof(title), "Radio ID %d", i + 1);
		snprintf(buf, sizeof(buf), "%u", s->extra_dmr_id[i]);
		form->extra_dmr_id[i] = entry_row(g, title, buf, 8);
	}

	g = group_new(page, "Passwords", "Leave blank / disable to clear programming passwords");
	snprintf(buf, sizeof(buf), "%u", s->power_on_password);
	form->power_on_password =
		entry_row(g, "Power-on password (0=default)",
			  s->power_on_password ? buf : "0", 8);
	form->radio_prog_pw_enabled =
		switch_row(g, "Radio programming password enabled", s->radio_prog_pw_enabled);
	snprintf(buf, sizeof(buf), "%u", s->radio_prog_password);
	form->radio_prog_password =
		entry_row(g, "Radio programming password",
			  s->radio_prog_pw_enabled ? buf : "", 8);
	form->pc_prog_password =
		entry_row(g, "PC programming password", s->pc_prog_password, 8);

	g = group_new(page, "Side buttons",
		      "Programmable side-key actions (qdmr ButtonAction codes)");
	form->side_btn1_short = tyt_btn_combo(g, "Side 1 short", s->side_btn1_short);
	form->side_btn1_long = tyt_btn_combo(g, "Side 1 long", s->side_btn1_long);
	form->side_btn2_short = tyt_btn_combo(g, "Side 2 short", s->side_btn2_short);
	form->side_btn2_long = tyt_btn_combo(g, "Side 2 long", s->side_btn2_long);
	form->long_press_ms =
		spin_row(g, "Long-press duration (ms)",
			 s->long_press_ms ? s->long_press_ms : 1000, 250, 63750);

	g = group_new(page, "One-touch",
		      "Six one-touch slots (assign via side-button One-touch 1–6 actions). "
		      "Contact/message 0 = none; otherwise 1-based indices.");
	for (int i = 0; i < CPS_TYT_ONETOUCH; i++) {
		char title[48];
		guint type_sel = s->onetouch[i].type <= 2 ? s->onetouch[i].type : 0;

		snprintf(title, sizeof(title), "Slot %d type", i + 1);
		form->ot_type[i] = combo_row(
			g, title,
			(const char *[]){ "Disabled", "Digital", "Analog", NULL },
			type_sel);
		snprintf(title, sizeof(title), "Slot %d action", i + 1);
		form->ot_action[i] = combo_row(
			g, title,
			(const char *[]){ "Call", "Message", "DTMF 1", "DTMF 2", "DTMF 3",
					  "DTMF 4", NULL },
			ot_action_index(s->onetouch[i].action));
		snprintf(title, sizeof(title), "Slot %d contact #", i + 1);
		form->ot_contact[i] =
			spin_row(g, title, s->onetouch[i].contact, 0, 10000);
		snprintf(title, sizeof(title), "Slot %d message #", i + 1);
		form->ot_message[i] =
			spin_row(g, title, s->onetouch[i].message, 0, 255);
	}

	g = group_new(page, "Radio menu",
		      "Hang time 0 = infinite; switches show/hide radio menu items");
	form->menu_hang_s =
		spin_row(g, "Menu hang time (s, 0=infinite)", s->menu_hang_s, 0, 30);
	form->menu_text_message = switch_row(g, "Text message", s->menu_text_message);
	form->menu_call_alert = switch_row(g, "Call alert", s->menu_call_alert);
	form->menu_contact_edit = switch_row(g, "Contact edit", s->menu_contact_edit);
	form->menu_manual_dial = switch_row(g, "Manual dial", s->menu_manual_dial);
	form->menu_radio_check = switch_row(g, "Radio check", s->menu_radio_check);
	form->menu_remote_monitor =
		switch_row(g, "Remote monitor", s->menu_remote_monitor);
	form->menu_radio_enable = switch_row(g, "Radio enable", s->menu_radio_enable);
	form->menu_radio_disable = switch_row(g, "Radio disable", s->menu_radio_disable);
	form->menu_scan = switch_row(g, "Scan", s->menu_scan);
	form->menu_scan_edit = switch_row(g, "Scan list edit", s->menu_scan_edit);
	form->menu_call_log_missed =
		switch_row(g, "Call log missed", s->menu_call_log_missed);
	form->menu_call_log_answered =
		switch_row(g, "Call log answered", s->menu_call_log_answered);
	form->menu_call_log_outgoing =
		switch_row(g, "Call log outgoing", s->menu_call_log_outgoing);
	form->menu_talkaround = switch_row(g, "Talkaround", s->menu_talkaround);
	form->menu_alert_tone = switch_row(g, "Alert tone", s->menu_alert_tone);
	form->menu_power = switch_row(g, "Power", s->menu_power);
	form->menu_backlight = switch_row(g, "Backlight", s->menu_backlight);
	form->menu_boot_screen = switch_row(g, "Intro screen", s->menu_boot_screen);
	form->menu_keypad_lock = switch_row(g, "Keypad lock", s->menu_keypad_lock);
	form->menu_led = switch_row(g, "LED indicator", s->menu_led);
	form->menu_squelch = switch_row(g, "Squelch", s->menu_squelch);
	form->menu_vox = switch_row(g, "VOX", s->menu_vox);
	form->menu_password = switch_row(g, "Password", s->menu_password);
	form->menu_display_mode = switch_row(g, "Display mode", s->menu_display_mode);
	form->menu_radio_prog =
		switch_row(g, "Program radio", s->menu_radio_prog);
	form->menu_gps = switch_row(g, "GPS settings", s->menu_gps);
	form->menu_recording = switch_row(g, "Recording", s->menu_recording);
	form->menu_group_call_match =
		switch_row(g, "Group call match", s->menu_group_call_match);
	form->menu_private_call_match =
		switch_row(g, "Private call match", s->menu_private_call_match);
	form->menu_hangtime_item =
		switch_row(g, "Menu hang-time item", s->menu_hangtime_item);
	form->menu_tx_mode = switch_row(g, "TX mode", s->menu_tx_mode);
	form->menu_zone_settings = switch_row(g, "Zone settings", s->menu_zone_settings);
	form->menu_new_zone = switch_row(g, "New zone", s->menu_new_zone);
	form->menu_edit_zone = switch_row(g, "Edit zone", s->menu_edit_zone);
	form->menu_new_scan_list =
		switch_row(g, "New scan list", s->menu_new_scan_list);
}

static void build_nicfw_page(SettingsForm *form, AdwPreferencesPage *page,
			     const struct cps_settings *s)
{
	AdwPreferencesGroup *g;
	char tone[32];

	g = group_new(page, "Receiver", NULL);
	form->squelch = spin_row(g, "Squelch", s->squelch, 0, 9);
	form->dual_watch = switch_row(g, "Dual watch", s->dual_watch);
	form->active_vfo = combo_row(g, "Active VFO",
				     (const char *[]){ "VFO A", "VFO B", NULL },
				     s->active_vfo ? 1 : 0);
	form->step = combo_row(
		g, "Step",
		(const char *[]){ "1.25 kHz", "2.5 kHz", "5 kHz", "6.25 kHz", "12.5 kHz",
				  "25 kHz", "50 kHz", NULL },
		step_index(s->step_hz));
	form->rf_gain = spin_row(g, "RF gain", s->rf_gain, 0, 42);
	form->ste = switch_row(g, "STE", s->ste);
	form->tone_monitor =
		combo_row(g, "Tone monitor", (const char *[]){ "Off", "On", "Clone", NULL },
			  CLAMP(s->tone_monitor, 0, 2));
	form->repeater_tone = entry_row(g, "Repeater tone", NULL, 0);
	if (s->repeater_tone)
		snprintf(tone, sizeof(tone), "%u.%u", s->repeater_tone / 10,
			 s->repeater_tone % 10);
	else
		snprintf(tone, sizeof(tone), "off");
	gtk_editable_set_text(GTK_EDITABLE(form->repeater_tone), tone);

	g = group_new(page, "Audio and transmit", NULL);
	form->mic_gain = spin_row(g, "Mic gain", s->mic_gain, 0, 9);
	form->vox = spin_row(g, "VOX", s->vox, 0, 15);
	form->vox_tail = spin_row(g, "VOX tail", s->vox_tail, 0, 5000);
	form->tx_timeout = spin_row(g, "TX timeout", s->tx_timeout, 0, 60);
	form->key_tones = switch_row(g, "Key tones", s->key_tones);

	g = group_new(page, "Display and device", NULL);
	form->lcd_brightness = spin_row(g, "LCD brightness", s->lcd_brightness, 0, 10);
	form->lcd_timeout = spin_row(g, "LCD timeout", s->lcd_timeout, 0, 60);
	form->power_save = switch_row(g, "Power save", s->power_save);
	form->bluetooth = switch_row(g, "Bluetooth", s->bluetooth);
	form->key_lock = switch_row(g, "Key lock", s->key_lock);
	form->scan_resume =
		combo_row(g, "Scan resume", (const char *[]){ "Time", "Hold", "Seek", NULL },
			  CLAMP(s->scan_resume, 0, 2));

	g = group_new(page, "nicFW extras",
		      "Additional TD-H3 / nicFW options stored in the settings block");
	form->ptt_mode = spin_row(g, "PTT mode", s->ptt_mode, 0, 15);
	form->batt_style = spin_row(g, "Battery style", s->batt_style, 0, 15);
	form->sbar_style = spin_row(g, "S-meter style", s->sbar_style, 0, 15);
	form->af_filters = spin_row(g, "AF filters", s->af_filters, 0, 15);
	form->dimmer = spin_row(g, "Dimmer", s->dimmer, 0, 15);
	form->noise_gate = spin_row(g, "Noise gate", s->noise_gate, 0, 15);
	form->pin_action = spin_row(g, "PIN action", s->pin_action, 0, 15);
	form->dual_watch_delay = spin_row(g, "Dual-watch delay", s->dual_watch_delay, 0, 255);
	form->auto_floor = switch_row(g, "Auto floor", s->auto_floor);
	form->lcd_inverted = switch_row(g, "LCD inverted", s->lcd_inverted);
	form->sbar_always_on = switch_row(g, "S-meter always on", s->sbar_always_on);
	form->tx_mod_meter = switch_row(g, "TX mod meter", s->tx_mod_meter);
	form->breathe = switch_row(g, "Breathe LED", s->breathe);

	g = group_new(page, "Splits and scan",
		      "RX/TX split offsets, TX deviation, and VFO scan parameters");
	form->rx_split = spin_row(g, "RX split (Hz)", s->rx_split, 0, 65535);
	form->tx_split = spin_row(g, "TX split (Hz)", s->tx_split, 0, 65535);
	form->tx_deviation = spin_row(g, "TX deviation", s->tx_deviation, 0, 255);
	form->scan_range = spin_row(g, "Scan range (Hz)", s->scan_range, 0, 65535);
	form->scan_persist = spin_row(g, "Scan persist", s->scan_persist, 0, 65535);
	form->ultra_scan = spin_row(g, "Ultra scan", s->ultra_scan, 0, 63);
	form->scan_update = switch_row(g, "Scan update", s->scan_update);
	form->gamma = spin_row(g, "Gamma", s->gamma, 0, 255);
	form->pin = spin_row(g, "PIN", s->pin, 0, 9999);

	if (s->have_group_labels) {
		g = group_new(page, "Group labels",
			      "Channel-group names shown on the radio (max 5 characters)");
		for (int i = 0; i < CPS_NF_GROUP_LABELS; i++) {
			char title[32];
			snprintf(title, sizeof(title), "Group %d", i);
			form->group_label[i] =
				entry_row(g, title, s->group_label[i], CPS_NF_GROUP_LABEL_LEN - 1);
		}
	}

	g = group_new(page, "More nicFW options",
		      "DTMF, IF, squelch noise, and related settings-block fields");
	form->dtmf_dev = spin_row(g, "DTMF deviation", s->dtmf_dev, 0, 255);
	form->dtmf_speed = spin_row(g, "DTMF speed", s->dtmf_speed, 0, 255);
	form->asl = spin_row(g, "ASL", s->asl, 0, 255);
	form->disable_fmt = switch_row(g, "Disable FMT", s->disable_fmt);
	form->if_freq = spin_row(g, "IF frequency", s->if_freq, 0, 255);
	form->locked_vfo = switch_row(g, "Locked VFO", s->locked_vfo);
	form->sub_tone_deviation =
		spin_row(g, "Sub-tone deviation", s->sub_tone_deviation, 0, 255);
	form->sq_noise_lev = spin_row(g, "Squelch noise level", s->sq_noise_lev, 0, 255);

	if (s->have_vfo_state) {
		for (int v = 0; v < 2; v++) {
			char title[32], chbuf[96];
			int off = 0;

			snprintf(title, sizeof(title), "VFO %c state", v ? 'B' : 'A');
			g = group_new(page, title,
				      "Mode, active group, and last channel per group (0–15)");
			form->vfo_mode[v] = combo_row(
				g, "Mode",
				(const char *[]){ "VFO", "Channel/Group", NULL },
				CLAMP(s->vfo_state[v].mode, 0, 1));
			form->vfo_group[v] =
				spin_row(g, "Group (0=channel)", s->vfo_state[v].group, 0, 15);
			form->vfo_last_group[v] =
				spin_row(g, "Last group", s->vfo_state[v].last_group, 0, 15);
			chbuf[0] = '\0';
			for (int i = 0; i < 16; i++) {
				int n = snprintf(chbuf + off, sizeof(chbuf) - (size_t)off,
						 "%s%u", i ? "," : "",
						 s->vfo_state[v].group_mode_channels[i]);
				if (n < 0 || off + n >= (int)sizeof(chbuf))
					break;
				off += n;
			}
			form->vfo_group_channels[v] =
				entry_row(g, "Group channels (16 × CSV)", chbuf, 0);
		}
	}

	if (s->have_calibration) {
		g = group_new(page, "Calibration",
			      "Xtal offset and PA max-power tables (0.1 W units for watts fields)");
		form->cal_xtal671 = spin_row(g, "Xtal 671", s->cal_xtal671, -128, 127);
		form->cal_pwr_watts_uhf =
			spin_row(g, "UHF max power (×0.1 W)", s->cal_max_power_watts_uhf, 0, 255);
		form->cal_pwr_set_uhf =
			spin_row(g, "UHF max power setting", s->cal_max_power_setting_uhf, 0,
				 255);
		form->cal_pwr_watts_vhf =
			spin_row(g, "VHF max power (×0.1 W)", s->cal_max_power_watts_vhf, 0, 255);
		form->cal_pwr_set_vhf =
			spin_row(g, "VHF max power setting", s->cal_max_power_setting_vhf, 0,
				 255);
	}
}

void cps_gtk_settings_reload(AppState *st)
{
	GtkWidget *child, *page, *apply, *outer;
	SettingsForm *form;
	struct cps_settings s;
	AdwPreferencesGroup *g;

	while ((child = gtk_widget_get_first_child(st->settings_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->settings_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->get_settings) {
		gtk_box_append(GTK_BOX(st->settings_host),
			       gtk_label_new("Settings are available for nicFW and TYT codeplugs."));
		return;
	}
	if (st->session->backend->get_settings(st->session, &s) != 0) {
		gtk_box_append(GTK_BOX(st->settings_host),
			       gtk_label_new("Could not load settings from codeplug."));
		return;
	}

	form = g_malloc0(sizeof(*form));
	form->st = st;

	outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_vexpand(outer, TRUE);
	gtk_widget_set_hexpand(outer, TRUE);

	page = adw_preferences_page_new();
	gtk_widget_set_vexpand(page, TRUE);
	gtk_widget_set_hexpand(page, TRUE);

	if (cps_gtk_is_tyt(st))
		build_tyt_page(form, ADW_PREFERENCES_PAGE(page), &s);
	else if (cps_gtk_is_nicfw(st))
		build_nicfw_page(form, ADW_PREFERENCES_PAGE(page), &s);
	else if (cps_gtk_is_openrtx(st)) {
		g = group_new(ADW_PREFERENCES_PAGE(page), "Codeplug header",
			      "OBCF author and description stored in the .rtxc header");
		form->intro_line1 = entry_row(g, "Author", s.intro_line1, 32);
		form->intro_line2 = entry_row(g, "Description", s.intro_line2, 32);
	} else {
		g = group_new(ADW_PREFERENCES_PAGE(page), "Settings",
			      "This backend exposes a generic settings subset");
		form->mic_gain = spin_row(g, "Mic gain", s.mic_gain, 0, 9);
		form->lcd_timeout = spin_row(g, "LCD timeout", s.lcd_timeout, 0, 60);
		form->vox = spin_row(g, "VOX", s.vox, 0, 15);
		form->key_tones = switch_row(g, "Key tones", s.key_tones);
		form->power_save = switch_row(g, "Power save", s.power_save);
		form->key_lock = switch_row(g, "Key lock", s.key_lock);
	}

	apply = gtk_button_new_with_label("Apply settings");
	gtk_widget_add_css_class(apply, "suggested-action");
	gtk_widget_set_halign(apply, GTK_ALIGN_START);
	gtk_widget_set_margin_start(apply, 12);
	gtk_widget_set_margin_end(apply, 12);
	gtk_widget_set_margin_bottom(apply, 12);
	g_signal_connect(apply, "clicked", G_CALLBACK(on_settings_apply), form);

	g_object_set_data_full(G_OBJECT(st->settings_host), "settings-form", form, g_free);
	gtk_box_append(GTK_BOX(outer), page);
	gtk_box_append(GTK_BOX(outer), apply);

	{
		GtkWidget *scroll = gtk_scrolled_window_new();
		gtk_widget_set_vexpand(scroll, TRUE);
		gtk_widget_set_hexpand(scroll, TRUE);
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), outer);
		gtk_box_append(GTK_BOX(st->settings_host), scroll);
	}
}

void cps_gtk_settings_build(AppState *st)
{
	st->settings_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->settings_host, TRUE);
	gtk_widget_set_vexpand(st->settings_host, TRUE);
	cps_gtk_settings_reload(st);
}
