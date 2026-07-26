#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	AppState *st;
	AdwEntryRow *intro_line1;
	AdwEntryRow *intro_line2;
	AdwSpinRow *squelch;
	AdwSwitchRow *dual_watch;
	AdwComboRow *active_vfo;
	AdwComboRow *step;
	AdwSpinRow *mic_gain;
	AdwSpinRow *lcd_brightness;
	AdwSpinRow *lcd_timeout;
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
} SettingsForm;

static const guint STEP_HZ[] = { 1250, 2500, 5000, 6250, 12500, 25000, 50000 };

static guint step_index(uint16_t hz)
{
	for (guint i = 0; i < G_N_ELEMENTS(STEP_HZ); i++) {
		if (STEP_HZ[i] == hz)
			return i;
	}
	return 4; /* 12.5 kHz */
}

static AdwPreferencesGroup *group_new(AdwPreferencesPage *page, const char *title,
				      const char *desc)
{
	AdwPreferencesGroup *g = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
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
	if (max_len > 0)
		adw_entry_row_set_max_length(row, max_len);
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

static void on_settings_apply(AdwButtonRow *btn, gpointer data)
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
	if (form->lcd_timeout)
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

	if (st->session->backend->put_settings(st->session, &s) != 0) {
		cps_gtk_toast(st, "Failed to apply settings");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_toast(st, "Settings applied");
	cps_gtk_set_status(st, "Settings updated");
}

void cps_gtk_settings_reload(AppState *st)
{
	GtkWidget *child, *page, *apply;
	SettingsForm *form;
	struct cps_settings s;
	AdwPreferencesGroup *g;
	int is_tyt = cps_gtk_is_tyt(st);
	int is_nicfw = cps_gtk_is_nicfw(st);
	char tone[32];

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

	page = adw_preferences_page_new();
	gtk_widget_set_vexpand(page, TRUE);
	gtk_widget_set_hexpand(page, TRUE);

	if (is_tyt) {
		g = group_new(ADW_PREFERENCES_PAGE(page), "Boot screen",
			      "Text shown when the radio powers on");
		form->intro_line1 = entry_row(g, "Intro line 1", s.intro_line1, 10);
		form->intro_line2 = entry_row(g, "Intro line 2", s.intro_line2, 10);

		g = group_new(ADW_PREFERENCES_PAGE(page), "Audio", NULL);
		form->mic_gain = spin_row(g, "Mic gain", s.mic_gain, 0, 6);
		form->vox = spin_row(g, "VOX sensitivity", s.vox ? s.vox : 1, 1, 10);
		form->key_tones = switch_row(g, "Keypad tones", s.key_tones);
		form->ste = switch_row(g, "Channel free tone", s.ste);
		form->tone_monitor = combo_row(
			g, "Monitor type",
			(const char *[]){ "Silent", "Open squelch", NULL },
			s.tone_monitor ? 1 : 0);

		g = group_new(ADW_PREFERENCES_PAGE(page), "Display & power", NULL);
		form->lcd_timeout = spin_row(g, "Backlight (seconds, 0 = always)",
					     s.lcd_timeout, 0, 15);
		form->power_save = switch_row(g, "Power save", s.power_save);
		form->key_lock = switch_row(g, "Password / key lock", s.key_lock);
	} else if (is_nicfw) {
		g = group_new(ADW_PREFERENCES_PAGE(page), "Receiver", NULL);
		form->squelch = spin_row(g, "Squelch", s.squelch, 0, 9);
		form->dual_watch = switch_row(g, "Dual watch", s.dual_watch);
		form->active_vfo = combo_row(g, "Active VFO",
					    (const char *[]){ "VFO A", "VFO B", NULL },
					    s.active_vfo ? 1 : 0);
		form->step = combo_row(
			g, "Step",
			(const char *[]){ "1.25 kHz", "2.5 kHz", "5 kHz", "6.25 kHz",
					  "12.5 kHz", "25 kHz", "50 kHz", NULL },
			step_index(s.step_hz));
		form->rf_gain = spin_row(g, "RF gain", s.rf_gain, 0, 42);
		form->ste = switch_row(g, "STE", s.ste);
		form->tone_monitor = combo_row(
			g, "Tone monitor", (const char *[]){ "Off", "On", "Clone", NULL },
			CLAMP(s.tone_monitor, 0, 2));
		form->repeater_tone = entry_row(g, "Repeater tone", NULL, 0);
		if (s.repeater_tone)
			snprintf(tone, sizeof(tone), "%u.%u", s.repeater_tone / 10,
				 s.repeater_tone % 10);
		else
			snprintf(tone, sizeof(tone), "off");
		gtk_editable_set_text(GTK_EDITABLE(form->repeater_tone), tone);

		g = group_new(ADW_PREFERENCES_PAGE(page), "Audio & transmit", NULL);
		form->mic_gain = spin_row(g, "Mic gain", s.mic_gain, 0, 9);
		form->vox = spin_row(g, "VOX", s.vox, 0, 15);
		form->vox_tail = spin_row(g, "VOX tail", s.vox_tail, 0, 5000);
		form->tx_timeout = spin_row(g, "TX timeout", s.tx_timeout, 0, 60);
		form->key_tones = switch_row(g, "Key tones", s.key_tones);

		g = group_new(ADW_PREFERENCES_PAGE(page), "Display & device", NULL);
		form->lcd_brightness = spin_row(g, "LCD brightness", s.lcd_brightness, 0, 10);
		form->lcd_timeout = spin_row(g, "LCD timeout", s.lcd_timeout, 0, 60);
		form->power_save = switch_row(g, "Power save", s.power_save);
		form->bluetooth = switch_row(g, "Bluetooth", s.bluetooth);
		form->key_lock = switch_row(g, "Key lock", s.key_lock);
		form->scan_resume = combo_row(
			g, "Scan resume", (const char *[]){ "Time", "Hold", "Seek", NULL },
			CLAMP(s.scan_resume, 0, 2));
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

	g = group_new(ADW_PREFERENCES_PAGE(page), NULL, NULL);
	apply = adw_button_row_new();
	adw_preferences_row_set_title(ADW_PREFERENCES_ROW(apply), "Apply settings");
	gtk_widget_add_css_class(apply, "suggested-action");
	g_signal_connect(apply, "activated", G_CALLBACK(on_settings_apply), form);
	adw_preferences_group_add(g, apply);

	g_object_set_data_full(G_OBJECT(st->settings_host), "settings-form", form, g_free);
	gtk_box_append(GTK_BOX(st->settings_host), page);
}

void cps_gtk_settings_build(AppState *st)
{
	st->settings_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->settings_host, TRUE);
	gtk_widget_set_vexpand(st->settings_host, TRUE);
	cps_gtk_settings_reload(st);
}
