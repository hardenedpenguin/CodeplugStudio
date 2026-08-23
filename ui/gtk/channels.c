#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

static const char *mod_name(AppState *st, int m)
{
	if (cps_gtk_is_anytone(st)) {
		static const char *names[] = { "Analog", "Digital", "MixA", "MixD" };
		if (m >= 0 && m <= 3)
			return names[m];
	} else {
		static const char *names[] = { "Auto", "FM", "AM", "USB" };
		if (m >= 0 && m <= 3)
			return names[m];
	}
	return "?";
}

static void format_mhz(uint32_t hz, char *buf, size_t n)
{
	snprintf(buf, n, "%.5f", hz / 1000000.0);
}

static void format_tone(uint16_t word, char *buf, size_t n)
{
	if (word == 0) {
		snprintf(buf, n, "off");
		return;
	}
	if (word <= 3000) {
		snprintf(buf, n, "%u.%u", word / 10, word % 10);
		return;
	}
	if (word & 0x8000u) {
		snprintf(buf, n, "DCS %03u %s", word & 0x1ffu,
			 (word & 0x4000u) ? "I" : "N");
		return;
	}
	snprintf(buf, n, "0x%04x", word);
}

typedef struct {
	AppState *st;
	struct cps_channel ch;
	GtkWindow *dialog;
	GtkEntry *name;
	GtkEntry *rx;
	GtkEntry *tx;
	GtkEntry *rx_tone;
	GtkEntry *tx_tone;
	GtkWidget *power_w;
	GtkEntry *groups;
	GtkDropDown *mod;
	GtkDropDown *bw;
	GtkDropDown *contact;
	GtkDropDown *radio_id;
	GtkDropDown *scan_list;
	GtkDropDown *rx_group;
	GtkSpinButton *color_code;
	GtkDropDown *timeslot;
	GtkDropDown *rx_only;
	int *contact_nums;
	int *radio_id_nums;
	int *scan_list_nums;
	int *rx_group_nums;
	int is_anytone;
} EditCtx;

static uint32_t parse_mhz(const char *s)
{
	double mhz = 0;
	if (!s || !*s)
		return 0;
	if (sscanf(s, "%lf", &mhz) != 1)
		return 0;
	if (mhz < 0)
		return 0;
	return (uint32_t)(mhz * 1000000.0 + 0.5);
}

static uint16_t parse_tone(const char *s)
{
	unsigned whole = 0, frac = 0, code = 0;
	char pol = 'N';

	if (!s || !*s || strcmp(s, "off") == 0)
		return 0;
	if (sscanf(s, "DCS %u %c", &code, &pol) == 2 ||
	    sscanf(s, "dcs %u %c", &code, &pol) == 2) {
		uint16_t w = (uint16_t)(0x8000u | (code & 0x1ffu));
		if (pol == 'I' || pol == 'i')
			w |= 0x4000u;
		return w;
	}
	if (sscanf(s, "%u.%u", &whole, &frac) == 2)
		return (uint16_t)(whole * 10u + (frac % 10u));
	if (sscanf(s, "%u", &whole) == 1)
		return (uint16_t)whole;
	return 0;
}

static void on_edit_save(GtkButton *btn, gpointer data)
{
	EditCtx *ctx = data;
	AppState *st = ctx->st;
	struct cps_channel ch = ctx->ch;
	const struct cps_backend *b;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->put_channel)
		return;
	b = st->session->backend;

	snprintf(ch.name, sizeof(ch.name), "%s", gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	ch.rx_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->rx)));
	ch.tx_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->tx)));
	ch.rx_tone = parse_tone(gtk_editable_get_text(GTK_EDITABLE(ctx->rx_tone)));
	ch.tx_tone = parse_tone(gtk_editable_get_text(GTK_EDITABLE(ctx->tx_tone)));
	if (ctx->is_anytone) {
		ch.tx_power = (uint8_t)gtk_drop_down_get_selected(GTK_DROP_DOWN(ctx->power_w));
	} else {
		unsigned p = 0;
		sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->power_w)), "%u", &p);
		ch.tx_power = (uint8_t)p;
	}
	if (ctx->groups)
		snprintf(ch.groups, sizeof(ch.groups), "%s",
			 gtk_editable_get_text(GTK_EDITABLE(ctx->groups)));
	ch.modulation = (int)gtk_drop_down_get_selected(ctx->mod);
	ch.bandwidth = (int)gtk_drop_down_get_selected(ctx->bw);
	ch.empty = 0;
	if (ctx->is_anytone) {
		guint i;
		if (ctx->contact && ctx->contact_nums) {
			i = gtk_drop_down_get_selected(ctx->contact);
			ch.contact = ctx->contact_nums[i];
		}
		if (ctx->radio_id && ctx->radio_id_nums) {
			i = gtk_drop_down_get_selected(ctx->radio_id);
			ch.radio_id = ctx->radio_id_nums[i];
		}
		if (ctx->scan_list && ctx->scan_list_nums) {
			i = gtk_drop_down_get_selected(ctx->scan_list);
			ch.scan_list = ctx->scan_list_nums[i];
		}
		if (ctx->rx_group && ctx->rx_group_nums) {
			i = gtk_drop_down_get_selected(ctx->rx_group);
			ch.rx_group = ctx->rx_group_nums[i];
		}
		if (ctx->color_code)
			ch.color_code = (uint8_t)gtk_spin_button_get_value_as_int(ctx->color_code);
		if (ctx->timeslot)
			ch.timeslot = gtk_drop_down_get_selected(ctx->timeslot) == 1 ? 2 : 1;
		if (ctx->rx_only)
			ch.rx_only = gtk_drop_down_get_selected(ctx->rx_only) ? 1 : 0;
	}

	if (b->put_channel(st->session, &ch) != 0) {
		cps_gtk_toast(st, "Failed to save channel");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_channels_reload(st);
	cps_gtk_set_status(st, "Updated CH%03d", ch.number);
}

static void free_edit_ctx(gpointer data, GObject *obj)
{
	EditCtx *ctx = data;
	(void)obj;
	g_free(ctx->contact_nums);
	g_free(ctx->radio_id_nums);
	g_free(ctx->scan_list_nums);
	g_free(ctx->rx_group_nums);
	g_free(ctx);
}

/* Build a "(none)" + labeled ref dropdown; nums[i] is 1-based slot (0=none). */
static GtkDropDown *make_ref_dropdown(char **labels, int *nums, int n, int selected,
				      int **out_nums)
{
	GtkStringList *model = gtk_string_list_new(NULL);
	GtkDropDown *dd;
	guint sel = 0;

	*out_nums = g_new(int, (gsize)n);
	for (int i = 0; i < n; i++) {
		gtk_string_list_append(model, labels[i]);
		(*out_nums)[i] = nums[i];
		if (nums[i] == selected)
			sel = (guint)i;
	}
	dd = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(model), NULL));
	gtk_drop_down_set_selected(dd, sel);
	return dd;
}

static void open_edit_dialog(AppState *st, const struct cps_channel *ch, int is_new)
{
	EditCtx *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *content, *grid;
	char title[64], buf[64];
	int row = 0;
	int anytone = cps_gtk_is_anytone(st);

	ctx->st = st;
	ctx->ch = *ch;
	ctx->is_anytone = anytone;

	snprintf(title, sizeof(title), "%s CH%03d", is_new ? "Add" : "Edit", ch->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 420, -1);
	g_object_weak_ref(G_OBJECT(dialog), free_edit_ctx, ctx);

	content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(content, 16);
	gtk_widget_set_margin_bottom(content, 16);
	gtk_widget_set_margin_start(content, 16);
	gtk_widget_set_margin_end(content, 16);
	gtk_window_set_child(GTK_WINDOW(dialog), content);

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(content), grid);

#define ADD_ROW(label, widget)                                                 \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(label);                          \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);         \
		row++;                                                         \
	} while (0)

	ctx->name = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), ch->name);
	gtk_entry_set_max_length(ctx->name, anytone ? 16 : 12);
	ADD_ROW("Name", GTK_WIDGET(ctx->name));

	ctx->rx = GTK_ENTRY(gtk_entry_new());
	format_mhz(ch->rx_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx), buf);
	ADD_ROW("RX MHz", GTK_WIDGET(ctx->rx));

	ctx->tx = GTK_ENTRY(gtk_entry_new());
	format_mhz(ch->tx_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx), buf);
	ADD_ROW("TX MHz", GTK_WIDGET(ctx->tx));

	ctx->rx_tone = GTK_ENTRY(gtk_entry_new());
	format_tone(ch->rx_tone, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx_tone), buf);
	ADD_ROW("RX tone", GTK_WIDGET(ctx->rx_tone));

	ctx->tx_tone = GTK_ENTRY(gtk_entry_new());
	format_tone(ch->tx_tone, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx_tone), buf);
	ADD_ROW("TX tone", GTK_WIDGET(ctx->tx_tone));

	if (anytone) {
		ctx->power_w = gtk_drop_down_new_from_strings(
			(const char *[]){ "Low", "Mid", "High", "Turbo", NULL });
		gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->power_w),
					   (guint)CLAMP(ch->tx_power, 0, 3));
		ADD_ROW("Power", ctx->power_w);
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"Analog", "Digital", "Mixed Analog", "Mixed Digital", NULL }));
	} else {
		ctx->power_w = GTK_WIDGET(gtk_entry_new());
		snprintf(buf, sizeof(buf), "%u", ch->tx_power);
		gtk_editable_set_text(GTK_EDITABLE(ctx->power_w), buf);
		ADD_ROW("Power", ctx->power_w);
		ctx->groups = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_text(GTK_EDITABLE(ctx->groups), ch->groups);
		gtk_entry_set_max_length(ctx->groups, 4);
		ADD_ROW("Groups", GTK_WIDGET(ctx->groups));
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "Auto", "FM", "AM", "USB", NULL }));
	}
	gtk_drop_down_set_selected(ctx->mod, (guint)CLAMP(ch->modulation, 0, 3));
	ADD_ROW("Mode", GTK_WIDGET(ctx->mod));

	ctx->bw = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "Wide", "Narrow", NULL }));
	gtk_drop_down_set_selected(ctx->bw, ch->bandwidth ? 1 : 0);
	ADD_ROW("Bandwidth", GTK_WIDGET(ctx->bw));

	if (anytone) {
		ctx->color_code = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 15, 1));
		gtk_spin_button_set_value(ctx->color_code, ch->color_code);
		ADD_ROW("Color code", GTK_WIDGET(ctx->color_code));
		ctx->timeslot = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "TS1", "TS2", NULL }));
		gtk_drop_down_set_selected(ctx->timeslot, ch->timeslot == 2 ? 1 : 0);
		ADD_ROW("Time slot", GTK_WIDGET(ctx->timeslot));
		ctx->rx_only = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "No", "Yes", NULL }));
		gtk_drop_down_set_selected(ctx->rx_only, ch->rx_only ? 1 : 0);
		ADD_ROW("RX only", GTK_WIDGET(ctx->rx_only));
	}

	if (anytone) {
		const struct cps_backend *b = st->session->backend;
		char **labels;
		int *nums;
		int n, cap, i;

		if (b->list_contacts) {
			struct cps_contact *list = g_new0(struct cps_contact, 1024);
			n = b->list_contacts(st->session, list, 1024);
			if (n < 0)
				n = 0;
			cap = n + 1;
			labels = g_new0(char *, (gsize)cap);
			nums = g_new0(int, (gsize)cap);
			labels[0] = g_strdup("(none)");
			nums[0] = 0;
			for (i = 0; i < n; i++) {
				labels[i + 1] = g_strdup_printf("#%04d %s", list[i].number,
								list[i].name);
				nums[i + 1] = list[i].number;
			}
			ctx->contact = make_ref_dropdown(labels, nums, cap, ch->contact,
							 &ctx->contact_nums);
			ADD_ROW("TX contact", GTK_WIDGET(ctx->contact));
			for (i = 0; i < cap; i++)
				g_free(labels[i]);
			g_free(labels);
			g_free(nums);
			g_free(list);
		}

		if (b->list_radio_ids) {
			struct cps_radio_id *list = g_new0(struct cps_radio_id, 256);
			n = b->list_radio_ids(st->session, list, 256);
			if (n < 0)
				n = 0;
			cap = n + 1;
			labels = g_new0(char *, (gsize)cap);
			nums = g_new0(int, (gsize)cap);
			labels[0] = g_strdup("(none)");
			nums[0] = 0;
			for (i = 0; i < n; i++) {
				labels[i + 1] = g_strdup_printf("#%03d %s (%u)", list[i].number,
								list[i].name, list[i].id);
				nums[i + 1] = list[i].number;
			}
			ctx->radio_id = make_ref_dropdown(labels, nums, cap, ch->radio_id,
							  &ctx->radio_id_nums);
			ADD_ROW("Radio ID", GTK_WIDGET(ctx->radio_id));
			for (i = 0; i < cap; i++)
				g_free(labels[i]);
			g_free(labels);
			g_free(nums);
			g_free(list);
		}

		if (b->list_scan_lists) {
			struct cps_scan_list *list = g_new0(struct cps_scan_list, 256);
			n = b->list_scan_lists(st->session, list, 256);
			if (n < 0)
				n = 0;
			cap = n + 1;
			labels = g_new0(char *, (gsize)cap);
			nums = g_new0(int, (gsize)cap);
			labels[0] = g_strdup("(none)");
			nums[0] = 0;
			for (i = 0; i < n; i++) {
				labels[i + 1] = g_strdup_printf("#%03d %s", list[i].number,
								list[i].name);
				nums[i + 1] = list[i].number;
			}
			ctx->scan_list = make_ref_dropdown(labels, nums, cap, ch->scan_list,
							   &ctx->scan_list_nums);
			ADD_ROW("Scan list", GTK_WIDGET(ctx->scan_list));
			for (i = 0; i < cap; i++)
				g_free(labels[i]);
			g_free(labels);
			g_free(nums);
			g_free(list);
		}

		if (b->list_rx_groups) {
			struct cps_rx_group *list = g_new0(struct cps_rx_group, 256);
			n = b->list_rx_groups(st->session, list, 256);
			if (n < 0)
				n = 0;
			cap = n + 1;
			labels = g_new0(char *, (gsize)cap);
			nums = g_new0(int, (gsize)cap);
			labels[0] = g_strdup("(none)");
			nums[0] = 0;
			for (i = 0; i < n; i++) {
				labels[i + 1] = g_strdup_printf("#%03d %s", list[i].number,
								list[i].name);
				nums[i + 1] = list[i].number;
			}
			ctx->rx_group = make_ref_dropdown(labels, nums, cap, ch->rx_group,
							  &ctx->rx_group_nums);
			ADD_ROW("RX group", GTK_WIDGET(ctx->rx_group));
			for (i = 0; i < cap; i++)
				g_free(labels[i]);
			g_free(labels);
			g_free(nums);
			g_free(list);
		}
	}
#undef ADD_ROW

	GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	GtkWidget *cancel = gtk_button_new_with_label("Cancel");
	GtkWidget *save = gtk_button_new_with_label("Save");
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_edit_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(content), actions);

	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	AppState *st = data;
	struct cps_channel *ch;
	(void)box;
	if (!row)
		return;
	ch = g_object_get_data(G_OBJECT(row), "channel");
	if (ch)
		open_edit_dialog(st, ch, 0);
}

static int remap_int(int v, int a, int b)
{
	if (v == a)
		return b;
	if (v == b)
		return a;
	return v;
}

/* Keep zone/scan memberships pointing at the same logical channels after a slot swap. */
static void remap_channel_slot_refs(AppState *st, int a, int b)
{
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || a == b)
		return;
	be = st->session->backend;

	if (be->list_zones && be->put_zone) {
		struct cps_zone *zones = g_new0(struct cps_zone, 256);
		int n = be->list_zones(st->session, zones, 256);
		for (int i = 0; i < n; i++) {
			int changed = 0;
			for (int j = 0; j < zones[i].nchannels; j++) {
				int v = remap_int(zones[i].channels[j], a, b);
				if (v != zones[i].channels[j]) {
					zones[i].channels[j] = v;
					changed = 1;
				}
			}
			for (int j = 0; j < zones[i].nchannels_b; j++) {
				int v = remap_int(zones[i].channels_b[j], a, b);
				if (v != zones[i].channels_b[j]) {
					zones[i].channels_b[j] = v;
					changed = 1;
				}
			}
			{
				int v = remap_int(zones[i].channel_a, a, b);
				if (v != zones[i].channel_a) {
					zones[i].channel_a = v;
					changed = 1;
				}
				v = remap_int(zones[i].channel_b, a, b);
				if (v != zones[i].channel_b) {
					zones[i].channel_b = v;
					changed = 1;
				}
			}
			if (changed)
				(void)be->put_zone(st->session, &zones[i]);
		}
		g_free(zones);
	}

	if (be->list_scan_lists && be->put_scan_list) {
		struct cps_scan_list *scans = g_new0(struct cps_scan_list, 256);
		int n = be->list_scan_lists(st->session, scans, 256);
		for (int i = 0; i < n; i++) {
			int changed = 0;
			for (int j = 0; j < scans[i].nmembers; j++) {
				int v = remap_int(scans[i].members[j], a, b);
				if (v != scans[i].members[j]) {
					scans[i].members[j] = v;
					changed = 1;
				}
			}
			if (changed)
				(void)be->put_scan_list(st->session, &scans[i]);
		}
		g_free(scans);
	}
}

static int swap_channel_slots(AppState *st, int na, int nb)
{
	struct cps_channel a, b;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->get_channel || !be->put_channel)
		return -1;
	if (be->get_channel(st->session, na, &a) != 0)
		return -1;
	if (be->get_channel(st->session, nb, &b) != 0)
		return -1;
	a.number = nb;
	b.number = na;
	if (be->put_channel(st->session, &a) != 0)
		return -1;
	if (be->put_channel(st->session, &b) != 0)
		return -1;
	remap_channel_slot_refs(st, na, nb);
	return 0;
}

static GtkListBoxRow *selected_channel_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "channel"))
		return NULL;
	return row;
}

static void select_channel_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_channel *ch;
		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		ch = g_object_get_data(G_OBJECT(child), "channel");
		if (ch && ch->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			gtk_widget_grab_focus(child);
			return;
		}
	}
}

static void on_move_channel(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_channel *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->channels_host), "channel-list");
	if (!list)
		return;
	row = selected_channel_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "channel");
	b = g_object_get_data(G_OBJECT(other), "channel");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_channel_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move channel");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_channels_reload(st);
	list = g_object_get_data(G_OBJECT(st->channels_host), "channel-list");
	if (list)
		select_channel_number(list, nb); /* channel data now lives in neighbor slot */
	cps_gtk_set_status(st, "Moved CH%03d ↔ CH%03d", na, nb);
}

static void on_channel_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_channel(data, -1);
}

static void on_channel_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_channel(data, 1);
}

static void on_add_channel(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	struct cps_channel *list;
	struct cps_channel ch;
	int n, num = 1, max_ch;
	int *used;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->list_channels)
		return;

	max_ch = cps_gtk_is_anytone(st) ? 4000 : 198;
	list = g_new0(struct cps_channel, (gsize)max_ch);
	used = g_new0(int, (gsize)max_ch + 1);
	n = st->session->backend->list_channels(st->session, list, (size_t)max_ch);
	if (n < 0)
		n = 0;
	for (int i = 0; i < n; i++) {
		if (list[i].number >= 1 && list[i].number <= max_ch)
			used[list[i].number] = 1;
	}
	while (num <= max_ch && used[num])
		num++;
	g_free(list);
	g_free(used);
	if (num > max_ch) {
		cps_gtk_toast(st, "No free channel slots");
		return;
	}

	memset(&ch, 0, sizeof(ch));
	ch.number = num;
	snprintf(ch.name, sizeof(ch.name), "CH%03d", num);
	ch.rx_hz = 146520000;
	ch.tx_hz = 146520000;
	ch.modulation = cps_gtk_is_anytone(st) ? 0 : 1;
	ch.tx_power = cps_gtk_is_anytone(st) ? 2 : 75;
	open_edit_dialog(st, &ch, 1);
}

void cps_gtk_channels_reload(AppState *st)
{
	GtkWidget *child;
	GtkWidget *scroller, *list, *toolbar, *add, *empty;
	struct cps_channel *channels;
	int n = 0, cap;
	static const CpsGtkCol cols[] = {
		{ "CH", 5, 0.0f, 0 },
		{ "Name", 14, 0.0f, 1 },
		{ "RX MHz", 11, 1.0f, 0 },
		{ "TX MHz", 11, 1.0f, 0 },
		{ "Mode", 8, 0.0f, 0 },
		{ "BW", 3, 0.5f, 0 },
		{ "RX tone", 10, 0.0f, 0 },
		{ "TX tone", 10, 0.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	while ((child = gtk_widget_get_first_child(st->channels_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->channels_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->list_channels) {
		empty = gtk_label_new("Open a codeplug or read from a radio to begin.");
		gtk_label_set_justify(GTK_LABEL(empty), GTK_JUSTIFY_CENTER);
		gtk_widget_set_vexpand(empty, TRUE);
		gtk_box_append(GTK_BOX(st->channels_host), empty);
		return;
	}

	cap = cps_gtk_is_anytone(st) ? 4000 : 256;
	channels = g_new0(struct cps_channel, (gsize)cap);
	n = st->session->backend->list_channels(st->session, channels, (size_t)cap);
	if (n < 0) {
		g_free(channels);
		empty = gtk_label_new("No codeplug loaded yet.");
		gtk_widget_set_vexpand(empty, TRUE);
		gtk_box_append(GTK_BOX(st->channels_host), empty);
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	add = gtk_button_new_with_label("Add channel");
	gtk_widget_add_css_class(add, "suggested-action");
	g_signal_connect(add, "clicked", G_CALLBACK(on_add_channel), st);
	gtk_box_append(GTK_BOX(toolbar), add);
	{
		GtkWidget *up = gtk_button_new_with_label("Move up");
		GtkWidget *down = gtk_button_new_with_label("Move down");
		g_signal_connect(up, "clicked", G_CALLBACK(on_channel_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_channel_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
	}
	{
		char summary[64];
		snprintf(summary, sizeof(summary), "%d channel%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->channels_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_widget_set_hexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_signal_connect(list, "row-activated", G_CALLBACK(on_row_activated), st);
	g_object_set_data(G_OBJECT(st->channels_host), "channel-list", list);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_channel *copy = g_memdup2(&channels[i], sizeof(channels[i]));
		char ch[8], rx[32], tx[32], rxt[24], txt[24];
		char mode[16];
		const char *cells[8];
		GtkWidget *row;

		snprintf(ch, sizeof(ch), "%03d", channels[i].number);
		format_mhz(channels[i].rx_hz, rx, sizeof(rx));
		format_mhz(channels[i].tx_hz, tx, sizeof(tx));
		format_tone(channels[i].rx_tone, rxt, sizeof(rxt));
		format_tone(channels[i].tx_tone, txt, sizeof(txt));
		snprintf(mode, sizeof(mode), "%s", mod_name(st, channels[i].modulation));

		cells[0] = ch;
		cells[1] = channels[i].name[0] ? channels[i].name : "(unnamed)";
		cells[2] = rx;
		cells[3] = tx;
		cells[4] = mode;
		cells[5] = channels[i].bandwidth ? "N" : "W";
		cells[6] = rxt;
		cells[7] = txt;

		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
					  cps_gtk_table_row(cols, cells, ncols, 0));
		g_object_set_data_full(G_OBJECT(row), "channel", copy, g_free);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	g_free(channels);

	if (n == 0) {
		empty = gtk_label_new("No programmed channels — click Add channel.");
		gtk_widget_set_margin_top(empty, 24);
		gtk_box_append(GTK_BOX(st->channels_host), empty);
	}

	gtk_box_append(GTK_BOX(st->channels_host), scroller);
}

void cps_gtk_channels_build(AppState *st)
{
	st->channels_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->channels_host, TRUE);
	gtk_widget_set_vexpand(st->channels_host, TRUE);
	cps_gtk_channels_reload(st);
}
