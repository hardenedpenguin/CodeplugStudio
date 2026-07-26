#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	AppState *st;
	GtkEntry *intro_line1;
	GtkEntry *intro_line2;
	GtkSpinButton *squelch;
	GtkDropDown *dual_watch;
	GtkDropDown *active_vfo;
	GtkDropDown *step;
	GtkSpinButton *mic_gain;
	GtkSpinButton *lcd_brightness;
	GtkSpinButton *lcd_timeout;
	GtkSpinButton *vox;
	GtkSpinButton *vox_tail;
	GtkSpinButton *tx_timeout;
	GtkDropDown *key_tones;
	GtkDropDown *power_save;
	GtkDropDown *bluetooth;
	GtkDropDown *key_lock;
	GtkSpinButton *rf_gain;
	GtkDropDown *ste;
	GtkDropDown *scan_resume;
	GtkDropDown *tone_monitor;
	GtkEntry *repeater_tone;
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

	s.squelch = (uint8_t)gtk_spin_button_get_value_as_int(form->squelch);
	s.dual_watch = (uint8_t)gtk_drop_down_get_selected(form->dual_watch);
	s.active_vfo = (uint8_t)gtk_drop_down_get_selected(form->active_vfo);
	s.step_hz = (uint16_t)STEP_HZ[gtk_drop_down_get_selected(form->step)];
	s.mic_gain = (uint8_t)gtk_spin_button_get_value_as_int(form->mic_gain);
	s.lcd_brightness = (uint8_t)gtk_spin_button_get_value_as_int(form->lcd_brightness);
	s.lcd_timeout = (uint8_t)gtk_spin_button_get_value_as_int(form->lcd_timeout);
	s.vox = (uint8_t)gtk_spin_button_get_value_as_int(form->vox);
	s.vox_tail = (uint16_t)gtk_spin_button_get_value_as_int(form->vox_tail);
	s.tx_timeout = (uint8_t)gtk_spin_button_get_value_as_int(form->tx_timeout);
	s.key_tones = (uint8_t)gtk_drop_down_get_selected(form->key_tones);
	s.power_save = (uint8_t)gtk_drop_down_get_selected(form->power_save);
	s.bluetooth = (uint8_t)gtk_drop_down_get_selected(form->bluetooth);
	s.key_lock = (uint8_t)gtk_drop_down_get_selected(form->key_lock);
	s.rf_gain = (uint8_t)gtk_spin_button_get_value_as_int(form->rf_gain);
	s.ste = (uint8_t)gtk_drop_down_get_selected(form->ste);
	s.scan_resume = (uint8_t)gtk_drop_down_get_selected(form->scan_resume);
	s.tone_monitor = (uint8_t)gtk_drop_down_get_selected(form->tone_monitor);
	{
		unsigned whole = 0, frac = 0;
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->repeater_tone));
		if (sscanf(t, "%u.%u", &whole, &frac) == 2)
			s.repeater_tone = (uint16_t)(whole * 10u + frac % 10u);
		else if (sscanf(t, "%u", &whole) == 1)
			s.repeater_tone = (uint16_t)whole;
		else
			s.repeater_tone = 0;
	}
	{
		const char *t = gtk_editable_get_text(GTK_EDITABLE(form->intro_line1));
		snprintf(s.intro_line1, sizeof(s.intro_line1), "%s", t ? t : "");
		t = gtk_editable_get_text(GTK_EDITABLE(form->intro_line2));
		snprintf(s.intro_line2, sizeof(s.intro_line2), "%s", t ? t : "");
	}

	if (st->session->backend->put_settings(st->session, &s) != 0) {
		cps_gtk_toast(st, "Failed to apply settings");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_toast(st, "Settings applied");
	cps_gtk_set_status(st, "Settings updated");
}

static GtkWidget *spin_u8(guint val, guint lo, guint hi)
{
	GtkWidget *s = gtk_spin_button_new_with_range(lo, hi, 1);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), val);
	return s;
}

static GtkDropDown *bool_dd(guint val)
{
	GtkDropDown *d = GTK_DROP_DOWN(
		gtk_drop_down_new_from_strings((const char *[]){ "Off", "On", NULL }));
	gtk_drop_down_set_selected(d, val ? 1 : 0);
	return d;
}

void cps_gtk_settings_reload(AppState *st)
{
	GtkWidget *child, *scroller, *apply, *box;
	SettingsForm *form;
	struct cps_settings s;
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

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(box, 8);
	gtk_widget_set_margin_end(box, 8);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), box);

	{
		GtkWidget *cols = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 28);
		GtkWidget *left = gtk_grid_new();
		GtkWidget *right = gtk_grid_new();
		int n = 0;

		gtk_widget_set_hexpand(cols, TRUE);
		gtk_grid_set_row_spacing(GTK_GRID(left), 8);
		gtk_grid_set_column_spacing(GTK_GRID(left), 12);
		gtk_grid_set_row_spacing(GTK_GRID(right), 8);
		gtk_grid_set_column_spacing(GTK_GRID(right), 12);
		gtk_widget_set_hexpand(left, TRUE);
		gtk_widget_set_hexpand(right, TRUE);
		gtk_box_append(GTK_BOX(cols), left);
		gtk_box_append(GTK_BOX(cols), right);
		gtk_box_append(GTK_BOX(box), cols);

#define ROW(label, widget)                                                     \
	do {                                                                   \
		GtkWidget *_grid = (n % 2 == 0) ? left : right;                \
		int _r = n / 2;                                                \
		GtkWidget *_l = gtk_label_new(label);                          \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(_grid), _l, 0, _r, 1, 1);             \
		gtk_widget_set_hexpand(GTK_WIDGET(widget), TRUE);              \
		gtk_grid_attach(GTK_GRID(_grid), GTK_WIDGET(widget), 1, _r, 1, 1); \
		n++;                                                           \
	} while (0)

		form->intro_line1 = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_text(GTK_EDITABLE(form->intro_line1), s.intro_line1);
		gtk_entry_set_max_length(form->intro_line1, 10);
		ROW("Intro line 1", form->intro_line1);
		form->intro_line2 = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_text(GTK_EDITABLE(form->intro_line2), s.intro_line2);
		gtk_entry_set_max_length(form->intro_line2, 10);
		ROW("Intro line 2", form->intro_line2);
		form->squelch = GTK_SPIN_BUTTON(spin_u8(s.squelch, 0, 9));
		ROW("Squelch", form->squelch);
		form->dual_watch = bool_dd(s.dual_watch);
		ROW("Dual watch", form->dual_watch);
		form->active_vfo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "VFO A", "VFO B", NULL }));
		gtk_drop_down_set_selected(form->active_vfo, s.active_vfo ? 1 : 0);
		ROW("Active VFO", form->active_vfo);
		form->step = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"1.25 kHz", "2.5 kHz", "5 kHz", "6.25 kHz", "12.5 kHz", "25 kHz",
			"50 kHz", NULL }));
		gtk_drop_down_set_selected(form->step, step_index(s.step_hz));
		ROW("Step", form->step);
		form->mic_gain = GTK_SPIN_BUTTON(spin_u8(s.mic_gain, 0, 9));
		ROW("Mic gain", form->mic_gain);
		form->lcd_brightness = GTK_SPIN_BUTTON(spin_u8(s.lcd_brightness, 0, 10));
		ROW("LCD brightness", form->lcd_brightness);
		form->lcd_timeout = GTK_SPIN_BUTTON(spin_u8(s.lcd_timeout, 0, 60));
		ROW("LCD timeout", form->lcd_timeout);
		form->vox = GTK_SPIN_BUTTON(spin_u8(s.vox, 0, 15));
		ROW("VOX", form->vox);
		form->vox_tail = GTK_SPIN_BUTTON(spin_u8(s.vox_tail, 0, 5000));
		ROW("VOX tail", form->vox_tail);
		form->tx_timeout = GTK_SPIN_BUTTON(spin_u8(s.tx_timeout, 0, 60));
		ROW("TX timeout", form->tx_timeout);
		form->key_tones = bool_dd(s.key_tones);
		ROW("Key tones", form->key_tones);
		form->power_save = bool_dd(s.power_save);
		ROW("Power save", form->power_save);
		form->bluetooth = bool_dd(s.bluetooth);
		ROW("Bluetooth", form->bluetooth);
		form->key_lock = bool_dd(s.key_lock);
		ROW("Key lock", form->key_lock);
		form->rf_gain = GTK_SPIN_BUTTON(spin_u8(s.rf_gain, 0, 42));
		ROW("RF gain", form->rf_gain);
		form->ste = bool_dd(s.ste);
		ROW("STE", form->ste);
		form->scan_resume = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "Time", "Hold", "Seek", NULL }));
		gtk_drop_down_set_selected(form->scan_resume, CLAMP(s.scan_resume, 0, 2));
		ROW("Scan resume", form->scan_resume);
		form->tone_monitor = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "Off", "On", "Clone", NULL }));
		gtk_drop_down_set_selected(form->tone_monitor, CLAMP(s.tone_monitor, 0, 2));
		ROW("Tone monitor", form->tone_monitor);
		form->repeater_tone = GTK_ENTRY(gtk_entry_new());
		if (s.repeater_tone)
			snprintf(tone, sizeof(tone), "%u.%u", s.repeater_tone / 10,
				 s.repeater_tone % 10);
		else
			snprintf(tone, sizeof(tone), "off");
		gtk_editable_set_text(GTK_EDITABLE(form->repeater_tone), tone);
		ROW("Repeater tone", form->repeater_tone);
#undef ROW
	}

	apply = gtk_button_new_with_label("Apply settings");
	gtk_widget_add_css_class(apply, "suggested-action");
	gtk_widget_set_halign(apply, GTK_ALIGN_START);
	g_signal_connect(apply, "clicked", G_CALLBACK(on_settings_apply), form);
	g_object_set_data_full(G_OBJECT(st->settings_host), "settings-form", form, g_free);
	gtk_box_append(GTK_BOX(box), apply);
	gtk_box_append(GTK_BOX(st->settings_host), scroller);
}

void cps_gtk_settings_build(AppState *st)
{
	st->settings_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->settings_host, TRUE);
	gtk_widget_set_vexpand(st->settings_host, TRUE);
	cps_gtk_settings_reload(st);
}
