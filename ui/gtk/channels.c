#include "app.h"
#include "table.h"

#include "cps_repeaters.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *mod_name(AppState *st, int m)
{
	if (cps_gtk_is_anytone(st)) {
		static const char *names[] = { "Analog", "Digital", "MixA", "MixD" };
		if (m >= 0 && m <= 3)
			return names[m];
	} else if (cps_gtk_is_tyt(st) || cps_gtk_is_openfw(st)) {
		return m ? "Digital" : "Analog";
	} else if (cps_gtk_is_openrtx(st)) {
		static const char *names[] = { "?", "FM", "DMR", "M17" };
		if (m >= 1 && m <= 3)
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
	GtkWidget *detail;
	GtkWidget *empty;
	GtkWidget *detail_scroll;
	GtkLabel *heading;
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
	GtkSpinButton *scan_list_spin; /* OpenRTX: OBCF index only (no bank table) */
	GtkSpinButton *rx_group_spin;
	GtkSpinButton *color_code;
	GtkDropDown *timeslot;
	GtkDropDown *rx_only;
	GtkDropDown *admit;
	GtkDropDown *m17_mode;
	GtkDropDown *m17_encr;
	GtkDropDown *m17_gps;
	GtkEntry *descr;
	GtkDropDown *has_geo;
	GtkEntry *lat;
	GtkEntry *lon;
	GtkEntry *alt_m;
	GtkWidget *apply;
	GtkWidget *dmr_box; /* digital rows: AnyTone / TYT / OpenRTX */
	int *contact_nums;
	int *radio_id_nums;
	int *scan_list_nums;
	int *rx_group_nums;
	int is_anytone;
	int is_tyt;
	int is_openrtx;
	int loaded;
} EditCtx;

static void channel_detail_clear(EditCtx *ctx);
static void channel_detail_load(EditCtx *ctx, const struct cps_channel *ch);
static void select_channel_number(GtkListBox *list, int number);
static void rebuild_dmr_pickers(EditCtx *ctx, const struct cps_channel *ch);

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

static void free_edit_ctx(gpointer data)
{
	EditCtx *ctx = data;
	g_free(ctx->contact_nums);
	g_free(ctx->radio_id_nums);
	g_free(ctx->scan_list_nums);
	g_free(ctx->rx_group_nums);
	g_free(ctx);
}

static GtkDropDown *make_ref_dropdown(char **labels, int *nums, int n, int selected,
				      int **out_nums)
{
	GtkStringList *model = gtk_string_list_new(NULL);
	GtkDropDown *dd;
	guint sel = 0;
	int found = 0;
	int count = n;

	for (int i = 0; i < n; i++) {
		if (nums[i] == selected) {
			found = 1;
			break;
		}
	}
	/* Preserve orphaned refs (e.g. deleted contact still stored on channel). */
	if (!found && selected != 0)
		count = n + 1;

	*out_nums = g_new(int, (gsize)count);
	for (int i = 0; i < n; i++) {
		gtk_string_list_append(model, labels[i]);
		(*out_nums)[i] = nums[i];
		if (nums[i] == selected)
			sel = (guint)i;
	}
	if (!found && selected != 0) {
		char orphan[48];
		snprintf(orphan, sizeof(orphan), "#%04d (missing)", selected);
		gtk_string_list_append(model, orphan);
		(*out_nums)[n] = selected;
		sel = (guint)n;
	}
	dd = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(model), NULL));
	gtk_drop_down_set_selected(dd, sel);
	return dd;
}

static void clear_box_children(GtkWidget *box)
{
	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(box)) != NULL)
		gtk_box_remove(GTK_BOX(box), child);
}

static void rebuild_dmr_pickers(EditCtx *ctx, const struct cps_channel *ch)
{
	const struct cps_backend *b;
	char **labels;
	int *nums;
	int n, cap, i;
	GtkWidget *grid;
	int row = 0;

	g_free(ctx->contact_nums);
	g_free(ctx->radio_id_nums);
	g_free(ctx->scan_list_nums);
	g_free(ctx->rx_group_nums);
	ctx->contact_nums = NULL;
	ctx->radio_id_nums = NULL;
	ctx->scan_list_nums = NULL;
	ctx->rx_group_nums = NULL;
	ctx->contact = NULL;
	ctx->radio_id = NULL;
	ctx->scan_list = NULL;
	ctx->rx_group = NULL;
	ctx->scan_list_spin = NULL;
	ctx->rx_group_spin = NULL;
	ctx->color_code = NULL;
	ctx->timeslot = NULL;
	ctx->rx_only = NULL;
	ctx->admit = NULL;
	ctx->m17_mode = NULL;
	ctx->m17_encr = NULL;
	ctx->m17_gps = NULL;

	if (!ctx->dmr_box)
		return;
	clear_box_children(ctx->dmr_box);

	if (!ctx->is_anytone && !ctx->is_tyt && !ctx->is_openrtx) {
		gtk_widget_set_visible(ctx->dmr_box, FALSE);
		return;
	}
	if (!ctx->st->session || !ctx->st->session->backend) {
		gtk_widget_set_visible(ctx->dmr_box, FALSE);
		return;
	}
	b = ctx->st->session->backend;
	gtk_widget_set_visible(ctx->dmr_box, TRUE);

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(ctx->dmr_box), grid);

#define ADD_DMR(label, widget)                                                 \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(label);                          \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_widget_set_hexpand(widget, FALSE);                         \
		gtk_widget_set_halign(widget, GTK_ALIGN_START);                \
		gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);         \
		row++;                                                         \
	} while (0)

	ctx->color_code = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 15, 1));
	gtk_spin_button_set_value(ctx->color_code, ch ? ch->color_code : 1);
	ADD_DMR(ctx->is_openrtx ? "CC / CAN" : "Color code", GTK_WIDGET(ctx->color_code));

	ctx->timeslot = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "TS1", "TS2", NULL }));
	gtk_drop_down_set_selected(ctx->timeslot, ch && ch->timeslot == 2 ? 1 : 0);
	ADD_DMR("Time slot", GTK_WIDGET(ctx->timeslot));

	if (ctx->is_openrtx) {
		guint m17m = ch && ch->m17_mode >= 1 && ch->m17_mode <= 3
				     ? (guint)(ch->m17_mode - 1)
				     : 0;
		guint m17e = ch && ch->m17_encr <= 2 ? ch->m17_encr : 0;
		ctx->m17_mode = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"Voice", "Data", "Voice + data", NULL }));
		gtk_drop_down_set_selected(ctx->m17_mode, m17m);
		ADD_DMR("M17 mode", GTK_WIDGET(ctx->m17_mode));
		ctx->m17_encr = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"Plain", "Scrambler", "AES", NULL }));
		gtk_drop_down_set_selected(ctx->m17_encr, m17e);
		ADD_DMR("M17 encryption", GTK_WIDGET(ctx->m17_encr));
		ctx->m17_gps = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "No", "Yes", NULL }));
		gtk_drop_down_set_selected(ctx->m17_gps, ch && ch->m17_gps ? 1 : 0);
		ADD_DMR("M17 GPS", GTK_WIDGET(ctx->m17_gps));
	}

	ctx->rx_only = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "No", "Yes", NULL }));
	gtk_drop_down_set_selected(ctx->rx_only, ch && ch->rx_only ? 1 : 0);
	ADD_DMR("RX only", GTK_WIDGET(ctx->rx_only));

	if (ctx->is_anytone) {
		guint admit_sel = ch ? ch->admit : 0;
		if (admit_sel > 3)
			admit_sel = 0;
		ctx->admit = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"Always", "Channel free", "Different CC / tone", "Same color code",
			NULL }));
		gtk_drop_down_set_selected(ctx->admit, admit_sel);
		ADD_DMR("Admit criterion", GTK_WIDGET(ctx->admit));
	}

	if (b->list_contacts) {
		struct cps_contact *list = g_new0(struct cps_contact, 1024);
		n = b->list_contacts(ctx->st->session, list, 1024);
		if (n < 0)
			n = 0;
		cap = n + 1;
		labels = g_new0(char *, (gsize)cap);
		nums = g_new0(int, (gsize)cap);
		labels[0] = g_strdup("(none)");
		nums[0] = 0;
		for (i = 0; i < n; i++) {
			labels[i + 1] =
				g_strdup_printf("#%04d %s", list[i].number, list[i].name);
			nums[i + 1] = list[i].number;
		}
		ctx->contact = make_ref_dropdown(labels, nums, cap, ch ? ch->contact : 0,
						 &ctx->contact_nums);
		ADD_DMR("TX contact", GTK_WIDGET(ctx->contact));
		for (i = 0; i < cap; i++)
			g_free(labels[i]);
		g_free(labels);
		g_free(nums);
		g_free(list);
	}

	if (ctx->is_anytone && b->list_radio_ids) {
		struct cps_radio_id *list = g_new0(struct cps_radio_id, 256);
		n = b->list_radio_ids(ctx->st->session, list, 256);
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
		ctx->radio_id = make_ref_dropdown(labels, nums, cap, ch ? ch->radio_id : 0,
						  &ctx->radio_id_nums);
		ADD_DMR("Radio ID", GTK_WIDGET(ctx->radio_id));
		for (i = 0; i < cap; i++)
			g_free(labels[i]);
		g_free(labels);
		g_free(nums);
		g_free(list);
	}

	if (b->list_scan_lists) {
		struct cps_scan_list *list = g_new0(struct cps_scan_list, 256);
		n = b->list_scan_lists(ctx->st->session, list, 256);
		if (n < 0)
			n = 0;
		cap = n + 1;
		labels = g_new0(char *, (gsize)cap);
		nums = g_new0(int, (gsize)cap);
		labels[0] = g_strdup("(none)");
		nums[0] = 0;
		for (i = 0; i < n; i++) {
			labels[i + 1] =
				g_strdup_printf("#%03d %s", list[i].number, list[i].name);
			nums[i + 1] = list[i].number;
		}
		ctx->scan_list = make_ref_dropdown(labels, nums, cap, ch ? ch->scan_list : 0,
						   &ctx->scan_list_nums);
		ADD_DMR("Scan list", GTK_WIDGET(ctx->scan_list));
		for (i = 0; i < cap; i++)
			g_free(labels[i]);
		g_free(labels);
		g_free(nums);
		g_free(list);
	} else if (ctx->is_openrtx) {
		ctx->scan_list_spin =
			GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 250, 1));
		gtk_spin_button_set_value(ctx->scan_list_spin, ch ? ch->scan_list : 0);
		ADD_DMR("Scan list #", GTK_WIDGET(ctx->scan_list_spin));
	}

	if (b->list_rx_groups) {
		struct cps_rx_group *list = g_new0(struct cps_rx_group, 256);
		n = b->list_rx_groups(ctx->st->session, list, 256);
		if (n < 0)
			n = 0;
		cap = n + 1;
		labels = g_new0(char *, (gsize)cap);
		nums = g_new0(int, (gsize)cap);
		labels[0] = g_strdup("(none)");
		nums[0] = 0;
		for (i = 0; i < n; i++) {
			labels[i + 1] =
				g_strdup_printf("#%03d %s", list[i].number, list[i].name);
			nums[i + 1] = list[i].number;
		}
		ctx->rx_group = make_ref_dropdown(labels, nums, cap, ch ? ch->rx_group : 0,
						  &ctx->rx_group_nums);
		ADD_DMR("RX group", GTK_WIDGET(ctx->rx_group));
		for (i = 0; i < cap; i++)
			g_free(labels[i]);
		g_free(labels);
		g_free(nums);
		g_free(list);
	} else if (ctx->is_openrtx) {
		ctx->rx_group_spin =
			GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 128, 1));
		gtk_spin_button_set_value(ctx->rx_group_spin, ch ? ch->rx_group : 0);
		ADD_DMR("RX group #", GTK_WIDGET(ctx->rx_group_spin));
	}
#undef ADD_DMR
}

static void on_channel_apply(GtkButton *btn, gpointer data)
{
	EditCtx *ctx = data;
	AppState *st;
	struct cps_channel ch;
	const struct cps_backend *b;
	int keep;
	(void)btn;

	if (!ctx->loaded || !ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->put_channel)
		return;
	st = ctx->st;
	b = st->session->backend;
	ch = ctx->ch;

	snprintf(ch.name, sizeof(ch.name), "%s", gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	ch.rx_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->rx)));
	ch.tx_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->tx)));
	ch.rx_tone = parse_tone(gtk_editable_get_text(GTK_EDITABLE(ctx->rx_tone)));
	ch.tx_tone = parse_tone(gtk_editable_get_text(GTK_EDITABLE(ctx->tx_tone)));
	if (ctx->is_anytone || ctx->is_tyt || ctx->is_openrtx) {
		ch.tx_power = (uint8_t)gtk_drop_down_get_selected(GTK_DROP_DOWN(ctx->power_w));
	} else {
		unsigned p = 0;
		sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->power_w)), "%u", &p);
		ch.tx_power = (uint8_t)p;
	}
	if (ctx->groups)
		snprintf(ch.groups, sizeof(ch.groups), "%s",
			 gtk_editable_get_text(GTK_EDITABLE(ctx->groups)));
	if (ctx->is_openrtx)
		ch.modulation = (int)gtk_drop_down_get_selected(ctx->mod) + 1; /* FM=1 */
	else
		ch.modulation = (int)gtk_drop_down_get_selected(ctx->mod);
	ch.bandwidth = (int)gtk_drop_down_get_selected(ctx->bw);
	ch.empty = 0;
	if (ctx->is_anytone || ctx->is_tyt || ctx->is_openrtx) {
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
		} else if (ctx->scan_list_spin) {
			ch.scan_list = gtk_spin_button_get_value_as_int(ctx->scan_list_spin);
		}
		if (ctx->rx_group && ctx->rx_group_nums) {
			i = gtk_drop_down_get_selected(ctx->rx_group);
			ch.rx_group = ctx->rx_group_nums[i];
		} else if (ctx->rx_group_spin) {
			ch.rx_group = gtk_spin_button_get_value_as_int(ctx->rx_group_spin);
		}
		if (ctx->color_code)
			ch.color_code = (uint8_t)gtk_spin_button_get_value_as_int(ctx->color_code);
		if (ctx->timeslot)
			ch.timeslot = gtk_drop_down_get_selected(ctx->timeslot) == 1 ? 2 : 1;
		if (ctx->rx_only)
			ch.rx_only = gtk_drop_down_get_selected(ctx->rx_only) ? 1 : 0;
		if (ctx->admit) {
			guint a = gtk_drop_down_get_selected(ctx->admit);
			ch.admit = a > 3 ? 0 : (uint8_t)a;
		}
		if (ctx->m17_mode)
			ch.m17_mode = (uint8_t)gtk_drop_down_get_selected(ctx->m17_mode) + 1;
		if (ctx->m17_encr)
			ch.m17_encr = (uint8_t)gtk_drop_down_get_selected(ctx->m17_encr);
		if (ctx->m17_gps)
			ch.m17_gps = gtk_drop_down_get_selected(ctx->m17_gps) ? 1 : 0;
		if (ctx->descr) {
			const char *d = gtk_editable_get_text(GTK_EDITABLE(ctx->descr));
			snprintf(ch.descr, sizeof(ch.descr), "%s", d ? d : "");
		}
		if (ctx->has_geo) {
			double lat = 0, lon = 0;
			int alt = 0;
			ch.has_geo = gtk_drop_down_get_selected(ctx->has_geo) ? 1 : 0;
			if (ctx->lat)
				sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->lat)), "%lf",
				       &lat);
			if (ctx->lon)
				sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->lon)), "%lf",
				       &lon);
			if (ctx->alt_m)
				sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->alt_m)), "%d",
				       &alt);
			ch.lat = lat;
			ch.lon = lon;
			ch.alt_m = (int16_t)CLAMP(alt, -500, 65000);
		}
	}

	if (b->put_channel(st->session, &ch) != 0) {
		cps_gtk_toast(st, "Failed to save channel");
		return;
	}
	keep = ch.number;
	cps_gtk_set_dirty(st, 1);
	cps_gtk_channels_reload(st);
	{
		GtkListBox *list = g_object_get_data(G_OBJECT(st->channels_host), "channel-list");
		if (list)
			select_channel_number(list, keep);
	}
	cps_gtk_set_status(st, "Updated CH%03d", keep);
}

/* Editor is a fixed-width form (labels + 16-char name / freq fields). */
#define CPS_CH_EDITOR_WIDTH 280

static EditCtx *build_channel_editor(AppState *st)
{
	EditCtx *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *box, *grid;
	int row = 0;

	ctx->st = st;
	ctx->is_anytone = cps_gtk_is_anytone(st);
	/* OpenFW (OpenGD77 / RadioFoundry) shares Analog/Digital + DMR fields with TYT UI. */
	ctx->is_tyt = cps_gtk_is_tyt(st) || cps_gtk_is_openfw(st);
	ctx->is_openrtx = cps_gtk_is_openrtx(st);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(box, 8);
	gtk_widget_set_margin_end(box, 4);
	gtk_widget_set_hexpand(box, FALSE);
	gtk_widget_set_halign(box, GTK_ALIGN_START);
	gtk_widget_set_vexpand(box, TRUE);
	ctx->detail = box;

	ctx->heading = GTK_LABEL(gtk_label_new(""));
	gtk_widget_set_halign(GTK_WIDGET(ctx->heading), GTK_ALIGN_START);
	gtk_widget_add_css_class(GTK_WIDGET(ctx->heading), "title-4");
	gtk_box_append(GTK_BOX(box), GTK_WIDGET(ctx->heading));

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(box), grid);

#define ADD_ROW(label, widget)                                                 \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(label);                          \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_widget_set_hexpand(widget, FALSE);                         \
		gtk_widget_set_halign(widget, GTK_ALIGN_START);                \
		gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);         \
		row++;                                                         \
	} while (0)

	ctx->name = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_max_length(ctx->name, 16);
	gtk_editable_set_width_chars(GTK_EDITABLE(ctx->name), 16);
	ADD_ROW("Name", GTK_WIDGET(ctx->name));

	ctx->rx = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_width_chars(GTK_EDITABLE(ctx->rx), 12);
	ADD_ROW("RX MHz", GTK_WIDGET(ctx->rx));
	ctx->tx = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_width_chars(GTK_EDITABLE(ctx->tx), 12);
	ADD_ROW("TX MHz", GTK_WIDGET(ctx->tx));
	ctx->rx_tone = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_width_chars(GTK_EDITABLE(ctx->rx_tone), 12);
	ADD_ROW("RX tone", GTK_WIDGET(ctx->rx_tone));
	ctx->tx_tone = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_width_chars(GTK_EDITABLE(ctx->tx_tone), 12);
	ADD_ROW("TX tone", GTK_WIDGET(ctx->tx_tone));

	if (ctx->is_anytone) {
		ctx->power_w = gtk_drop_down_new_from_strings(
			(const char *[]){ "Low", "Mid", "High", "Turbo", NULL });
		ADD_ROW("Power", ctx->power_w);
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){
			"Analog", "Digital", "Mixed Analog", "Mixed Digital", NULL }));
	} else if (ctx->is_tyt) {
		ctx->power_w = gtk_drop_down_new_from_strings(
			(const char *[]){ "Low", "Mid", "High", NULL });
		ADD_ROW("Power", ctx->power_w);
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "Analog", "Digital", NULL }));
	} else if (ctx->is_openrtx) {
		ctx->power_w = gtk_drop_down_new_from_strings(
			(const char *[]){ "Low", "Mid", "High", NULL });
		ADD_ROW("Power", ctx->power_w);
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "FM", "DMR", "M17", NULL }));
	} else {
		ctx->power_w = GTK_WIDGET(gtk_entry_new());
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->power_w), 6);
		ADD_ROW("Power", ctx->power_w);
		ctx->groups = GTK_ENTRY(gtk_entry_new());
		gtk_entry_set_max_length(ctx->groups, 4);
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->groups), 4);
		ADD_ROW("Groups", GTK_WIDGET(ctx->groups));
		ctx->mod = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "Auto", "FM", "AM", "USB", NULL }));
	}
	ADD_ROW("Mode", GTK_WIDGET(ctx->mod));

	ctx->bw = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "Wide", "Narrow", NULL }));
	ADD_ROW("Bandwidth", GTK_WIDGET(ctx->bw));
	if (ctx->is_openrtx) {
		ctx->descr = GTK_ENTRY(gtk_entry_new());
		gtk_entry_set_max_length(ctx->descr, 32);
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->descr), 16);
		ADD_ROW("Description", GTK_WIDGET(ctx->descr));
		ctx->has_geo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "No", "Yes", NULL }));
		ADD_ROW("Store location", GTK_WIDGET(ctx->has_geo));
		ctx->lat = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->lat), 12);
		ADD_ROW("Latitude", GTK_WIDGET(ctx->lat));
		ctx->lon = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->lon), 12);
		ADD_ROW("Longitude", GTK_WIDGET(ctx->lon));
		ctx->alt_m = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_width_chars(GTK_EDITABLE(ctx->alt_m), 8);
		ADD_ROW("Altitude m MSL", GTK_WIDGET(ctx->alt_m));
	}
#undef ADD_ROW

	ctx->dmr_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_box_append(GTK_BOX(box), ctx->dmr_box);

	ctx->apply = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ctx->apply, "suggested-action");
	gtk_widget_set_halign(ctx->apply, GTK_ALIGN_START);
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_channel_apply), ctx);
	gtk_box_append(GTK_BOX(box), ctx->apply);

	ctx->detail_scroll = gtk_scrolled_window_new();
	gtk_widget_set_hexpand(ctx->detail_scroll, FALSE);
	gtk_widget_set_halign(ctx->detail_scroll, GTK_ALIGN_START);
	gtk_widget_set_vexpand(ctx->detail_scroll, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(
		GTK_SCROLLED_WINDOW(ctx->detail_scroll), TRUE);
	gtk_widget_set_size_request(ctx->detail_scroll, CPS_CH_EDITOR_WIDTH, -1);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ctx->detail_scroll), box);

	ctx->empty = gtk_label_new("Select a channel to edit.");
	gtk_widget_set_hexpand(ctx->empty, FALSE);
	gtk_widget_set_vexpand(ctx->empty, TRUE);
	gtk_label_set_justify(GTK_LABEL(ctx->empty), GTK_JUSTIFY_CENTER);
	gtk_widget_set_halign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(ctx->empty, GTK_ALIGN_CENTER);

	channel_detail_clear(ctx);
	return ctx;
}

static void channel_detail_clear(EditCtx *ctx)
{
	ctx->loaded = 0;
	memset(&ctx->ch, 0, sizeof(ctx->ch));
	gtk_label_set_text(ctx->heading, "Channel");
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), "");
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx), "");
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx), "");
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx_tone), "off");
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx_tone), "off");
	gtk_widget_set_sensitive(ctx->detail, FALSE);
	gtk_widget_set_visible(ctx->empty, TRUE);
	gtk_widget_set_visible(ctx->detail_scroll, FALSE);
}

static void channel_detail_load(EditCtx *ctx, const struct cps_channel *ch)
{
	char title[64], buf[64];

	ctx->ch = *ch;
	ctx->loaded = 1;
	snprintf(title, sizeof(title), "CH%03d", ch->number);
	gtk_label_set_text(ctx->heading, title);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), ch->name);
	format_mhz(ch->rx_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx), buf);
	format_mhz(ch->tx_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx), buf);
	format_tone(ch->rx_tone, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->rx_tone), buf);
	format_tone(ch->tx_tone, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->tx_tone), buf);

	if (ctx->is_anytone) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->power_w),
					   (guint)CLAMP(ch->tx_power, 0, 3));
		gtk_drop_down_set_selected(ctx->mod, (guint)CLAMP(ch->modulation, 0, 3));
	} else if (ctx->is_tyt) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->power_w),
					   (guint)CLAMP(ch->tx_power, 0, 2));
		gtk_drop_down_set_selected(ctx->mod, ch->modulation ? 1 : 0);
	} else if (ctx->is_openrtx) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->power_w),
					   (guint)CLAMP(ch->tx_power, 0, 2));
		{
			int m = ch->modulation;
			if (m < 1 || m > 3)
				m = 1;
			gtk_drop_down_set_selected(ctx->mod, (guint)(m - 1));
		}
		if (ctx->descr)
			gtk_editable_set_text(GTK_EDITABLE(ctx->descr),
					      ch->descr[0] ? ch->descr : "");
		if (ctx->has_geo)
			gtk_drop_down_set_selected(ctx->has_geo, ch->has_geo ? 1 : 0);
		if (ctx->lat) {
			snprintf(buf, sizeof(buf), "%.5f", ch->lat);
			gtk_editable_set_text(GTK_EDITABLE(ctx->lat), buf);
		}
		if (ctx->lon) {
			snprintf(buf, sizeof(buf), "%.5f", ch->lon);
			gtk_editable_set_text(GTK_EDITABLE(ctx->lon), buf);
		}
		if (ctx->alt_m) {
			snprintf(buf, sizeof(buf), "%d", (int)ch->alt_m);
			gtk_editable_set_text(GTK_EDITABLE(ctx->alt_m), buf);
		}
	} else {
		snprintf(buf, sizeof(buf), "%u", ch->tx_power);
		gtk_editable_set_text(GTK_EDITABLE(ctx->power_w), buf);
		if (ctx->groups)
			gtk_editable_set_text(GTK_EDITABLE(ctx->groups), ch->groups);
		gtk_drop_down_set_selected(ctx->mod, (guint)CLAMP(ch->modulation, 0, 3));
	}
	gtk_drop_down_set_selected(ctx->bw, ch->bandwidth ? 1 : 0);
	rebuild_dmr_pickers(ctx, ch);

	gtk_widget_set_sensitive(ctx->detail, TRUE);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail_scroll, TRUE);
}

static void on_channel_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	EditCtx *ctx = data;
	struct cps_channel *ch;
	(void)box;

	if (!row) {
		channel_detail_clear(ctx);
		return;
	}
	ch = g_object_get_data(G_OBJECT(row), "channel");
	if (ch)
		channel_detail_load(ctx, ch);
	else
		channel_detail_clear(ctx);
}

static int remap_int(int v, int a, int b)
{
	if (v == a)
		return b;
	if (v == b)
		return a;
	return v;
}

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
		select_channel_number(list, nb);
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

static GdkContentProvider *on_channel_drag_prepare(GtkDragSource *source, double x, double y,
						   gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_channel *ch = g_object_get_data(G_OBJECT(widget), "channel");
	(void)x;
	(void)y;
	(void)data;

	if (!ch)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, ch->number);
}

static gboolean on_channel_drop(GtkDropTarget *target, const GValue *value, double x, double y,
				gpointer data)
{
	AppState *st = data;
	GtkListBox *list =
		GTK_LIST_BOX(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target)));
	GtkListBoxRow *dest;
	struct cps_channel *dch;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dch = g_object_get_data(G_OBJECT(dest), "channel");
	if (!dch)
		return FALSE;
	dest_num = dch->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_channel_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder channel");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_channels_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->channels_host), "channel-list");
		if (reloaded)
			select_channel_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved CH%03d ↔ CH%03d", src_num, dest_num);
	return TRUE;
}

static void channel_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_channel_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void channel_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_channel_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

typedef struct {
	AppState *st;
	GtkWindow *win;
	GtkEntry *city;
	GtkEntry *state;
	GtkEntry *grid;
	GtkSpinButton *radius;
	GtkCheckButton *band_2m;
	GtkCheckButton *band_70cm;
	GtkCheckButton *band_125;
	GtkCheckButton *band_6m;
	GtkCheckButton *band_gmrs;
	GtkCheckButton *mode_fm;
	GtkCheckButton *mode_dmr;
	GtkCheckButton *fetch;
	GtkListBox *results;
	GtkLabel *status;
	struct cps_repeater_db near;
} RptImportCtx;

static void rpt_import_free(RptImportCtx *ctx)
{
	if (!ctx)
		return;
	cps_rpt_free(&ctx->near);
	g_free(ctx);
}

static void on_rpt_win_destroy(GtkWidget *w, gpointer data)
{
	(void)w;
	rpt_import_free(data);
}

static uint32_t rpt_bands_from_ui(RptImportCtx *ctx)
{
	uint32_t bands = 0;
	if (gtk_check_button_get_active(ctx->band_2m))
		bands |= CPS_RPT_BAND_2M;
	if (gtk_check_button_get_active(ctx->band_70cm))
		bands |= CPS_RPT_BAND_70CM;
	if (gtk_check_button_get_active(ctx->band_125))
		bands |= CPS_RPT_BAND_125CM;
	if (gtk_check_button_get_active(ctx->band_6m))
		bands |= CPS_RPT_BAND_6M;
	if (gtk_check_button_get_active(ctx->band_gmrs))
		bands |= CPS_RPT_BAND_GMRS;
	return bands ? bands : (CPS_RPT_BAND_2M | CPS_RPT_BAND_70CM);
}

static uint32_t rpt_modes_from_ui(RptImportCtx *ctx)
{
	uint32_t modes = 0;
	if (gtk_check_button_get_active(ctx->mode_fm))
		modes |= CPS_RPT_MODE_FM;
	if (gtk_check_button_get_active(ctx->mode_dmr))
		modes |= CPS_RPT_MODE_DMR;
	return modes ? modes : CPS_RPT_MODE_ALL;
}

static void rpt_clear_results(RptImportCtx *ctx)
{
	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(GTK_WIDGET(ctx->results))) != NULL)
		gtk_list_box_remove(ctx->results, child);
	cps_rpt_free(&ctx->near);
	cps_rpt_init(&ctx->near);
}

static void on_rpt_search(GtkButton *btn, gpointer data)
{
	RptImportCtx *ctx = data;
	char cache[512];
	const char *city, *state, *grid;
	double lat = 0, lon = 0, radius_mi;
	struct cps_repeater_db all;
	struct cps_repeater_query q;
	size_t i;
	int force;
	(void)btn;

	city = gtk_editable_get_text(GTK_EDITABLE(ctx->city));
	state = gtk_editable_get_text(GTK_EDITABLE(ctx->state));
	grid = gtk_editable_get_text(GTK_EDITABLE(ctx->grid));
	if (city && city[0]) {
		gtk_label_set_text(ctx->status, "Looking up city…");
		while (g_main_context_pending(NULL))
			g_main_context_iteration(NULL, FALSE);
		if (cps_rpt_geocode_city_state(city, state, &lat, &lon) != 0) {
			gtk_label_set_text(ctx->status,
					   "Could not find that city/state.");
			return;
		}
	} else if (grid && grid[0]) {
		if (cps_rpt_grid_to_latlon(grid, &lat, &lon) != 0) {
			gtk_label_set_text(ctx->status, "Invalid Maidenhead grid.");
			return;
		}
	} else {
		gtk_label_set_text(ctx->status,
				   "Enter a city (and state) or a grid square.");
		return;
	}

	force = gtk_check_button_get_active(ctx->fetch);
	gtk_label_set_text(ctx->status, force ? "Downloading Hearham list…"
					      : "Loading repeater cache…");
	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);

	if (cps_rpt_ensure(cache, sizeof(cache), force, -1, NULL, NULL) != 0) {
		gtk_label_set_text(ctx->status, "Could not download Hearham repeater list.");
		return;
	}

	cps_rpt_init(&all);
	if (cps_rpt_load_json(&all, cache) != 0) {
		gtk_label_set_text(ctx->status, "Could not parse repeater cache.");
		return;
	}

	radius_mi = gtk_spin_button_get_value(ctx->radius);
	memset(&q, 0, sizeof(q));
	q.lat = lat;
	q.lon = lon;
	q.radius_km = radius_mi * CPS_RPT_MI_TO_KM;
	q.bands = rpt_bands_from_ui(ctx);
	q.modes = rpt_modes_from_ui(ctx);
	q.operational_only = 1;
	if (ctx->st->session && ctx->st->session->backend) {
		uint32_t cap = ctx->st->session->backend->capabilities;
		if (!(cap & CPS_CAP_CHANNELS_DMR))
			q.modes &= ~CPS_RPT_MODE_DMR;
		if (!(cap & CPS_CAP_CHANNELS_ANALOG))
			q.modes &= ~CPS_RPT_MODE_FM;
		if (!q.modes)
			q.modes = CPS_RPT_MODE_ALL;
	}

	rpt_clear_results(ctx);
	if (cps_rpt_filter(&all, &ctx->near, &q) != 0) {
		cps_rpt_free(&all);
		gtk_label_set_text(ctx->status, "Filter failed.");
		return;
	}
	cps_rpt_free(&all);

	for (i = 0; i < ctx->near.count; i++) {
		struct cps_repeater *r = &ctx->near.items[i];
		GtkWidget *row, *check;
		char label[160];
		char tone[24];

		if (r->tx_tone)
			snprintf(tone, sizeof(tone), "T%u.%u", r->tx_tone / 10,
				 r->tx_tone % 10);
		else if (r->is_dmr)
			snprintf(tone, sizeof(tone), "CC%u", r->color_code);
		else
			snprintf(tone, sizeof(tone), "CSQ");

		snprintf(label, sizeof(label), "%.1f mi  %s  %.4f  %s  %s  %s",
			 r->dist_km * CPS_RPT_KM_TO_MI, r->callsign, r->rx_hz / 1e6, tone,
			 r->mode[0] ? r->mode : "?", r->city[0] ? r->city : "");
		check = gtk_check_button_new_with_label(label);
		gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE);
		g_object_set_data(G_OBJECT(check), "rpt-index", GINT_TO_POINTER((int)i));
		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), check);
		gtk_list_box_append(ctx->results, row);
	}

	{
		char msg[96];
		snprintf(msg, sizeof(msg),
			 "%zu repeater%s within %.0f mi (data from Hearham.com)",
			 ctx->near.count, ctx->near.count == 1 ? "" : "s", radius_mi);
		gtk_label_set_text(ctx->status, msg);
	}
}

static void on_rpt_add_selected(GtkButton *btn, gpointer data)
{
	RptImportCtx *ctx = data;
	GtkWidget *child;
	struct cps_repeater *sel = NULL;
	size_t nsel = 0, cap = 0, skipped = 0;
	int imported;
	(void)btn;

	if (!ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->put_channel) {
		gtk_label_set_text(ctx->status, "No editable codeplug open.");
		return;
	}

	for (child = gtk_widget_get_first_child(GTK_WIDGET(ctx->results)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		GtkWidget *check;
		int idx;
		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		check = gtk_list_box_row_get_child(GTK_LIST_BOX_ROW(child));
		if (!GTK_IS_CHECK_BUTTON(check) ||
		    !gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
			continue;
		idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(check), "rpt-index"));
		if (idx < 0 || (size_t)idx >= ctx->near.count)
			continue;
		if (nsel + 1 > cap) {
			size_t ncap = cap ? cap * 2 : 64;
			struct cps_repeater *n =
				realloc(sel, ncap * sizeof(*sel));
			if (!n)
				break;
			sel = n;
			cap = ncap;
		}
		sel[nsel++] = ctx->near.items[idx];
	}

	if (nsel == 0) {
		gtk_label_set_text(ctx->status, "Select at least one repeater.");
		free(sel);
		return;
	}

	imported = cps_rpt_import_channels(ctx->st->session, sel, nsel, &skipped);
	free(sel);
	if (imported < 0) {
		gtk_label_set_text(ctx->status, "Import failed.");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	cps_gtk_channels_reload(ctx->st);
	cps_gtk_set_status(ctx->st, "Imported %d repeaters (%zu skipped)", imported,
			   skipped);
	cps_gtk_toast(ctx->st, "Repeaters imported");
	gtk_window_destroy(ctx->win);
}

static void on_import_repeaters(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	RptImportCtx *ctx;
	GtkWidget *win, *box, *grid, *scroll, *btn_row, *search, *add;
	GtkWidget *bands, *modes;
	uint32_t cap;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->put_channel)
		return;

	ctx = g_new0(RptImportCtx, 1);
	ctx->st = st;
	cps_rpt_init(&ctx->near);

	win = gtk_window_new();
	ctx->win = GTK_WINDOW(win);
	gtk_window_set_title(GTK_WINDOW(win), "Import nearby repeaters");
	gtk_window_set_transient_for(GTK_WINDOW(win), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(win), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(win), 720, 560);
	g_signal_connect(win, "destroy", G_CALLBACK(on_rpt_win_destroy), ctx);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_top(box, 12);
	gtk_widget_set_margin_bottom(box, 12);
	gtk_widget_set_margin_start(box, 12);
	gtk_widget_set_margin_end(box, 12);
	gtk_window_set_child(GTK_WINDOW(win), box);

	gtk_box_append(GTK_BOX(box),
		       gtk_label_new("Search Hearham.com by city/state or grid, then add "
				     "selected repeaters as channels."));

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
	gtk_box_append(GTK_BOX(box), grid);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("City"), 0, 0, 1, 1);
	ctx->city = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_placeholder_text(ctx->city, "Alvin");
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->city), 1, 0, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("State"), 2, 0, 1, 1);
	ctx->state = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_placeholder_text(ctx->state, "TX");
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->state), 3, 0, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("or grid"), 0, 1, 1, 1);
	ctx->grid = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_placeholder_text(ctx->grid, "EL29");
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->grid), 1, 1, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Radius mi"), 2, 1, 1, 1);
	ctx->radius = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(1, 500, 1));
	gtk_spin_button_set_value(ctx->radius, 30);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->radius), 3, 1, 1, 1);

	bands = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	ctx->band_2m = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("2m"));
	ctx->band_70cm = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("70cm"));
	ctx->band_125 = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("1.25m"));
	ctx->band_6m = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("6m"));
	ctx->band_gmrs = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("GMRS"));
	gtk_check_button_set_active(ctx->band_2m, TRUE);
	gtk_check_button_set_active(ctx->band_70cm, TRUE);
	gtk_box_append(GTK_BOX(bands), GTK_WIDGET(ctx->band_2m));
	gtk_box_append(GTK_BOX(bands), GTK_WIDGET(ctx->band_70cm));
	gtk_box_append(GTK_BOX(bands), GTK_WIDGET(ctx->band_125));
	gtk_box_append(GTK_BOX(bands), GTK_WIDGET(ctx->band_6m));
	gtk_box_append(GTK_BOX(bands), GTK_WIDGET(ctx->band_gmrs));
	gtk_box_append(GTK_BOX(box), bands);

	modes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	ctx->mode_fm = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("FM / analog"));
	ctx->mode_dmr = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("DMR"));
	gtk_check_button_set_active(ctx->mode_fm, TRUE);
	cap = st->session->backend->capabilities;
	gtk_check_button_set_active(ctx->mode_dmr, (cap & CPS_CAP_CHANNELS_DMR) != 0);
	gtk_widget_set_sensitive(GTK_WIDGET(ctx->mode_dmr),
				 (cap & CPS_CAP_CHANNELS_DMR) != 0);
	gtk_box_append(GTK_BOX(modes), GTK_WIDGET(ctx->mode_fm));
	gtk_box_append(GTK_BOX(modes), GTK_WIDGET(ctx->mode_dmr));
	ctx->fetch = GTK_CHECK_BUTTON(
		gtk_check_button_new_with_label("Refresh Hearham cache"));
	gtk_box_append(GTK_BOX(modes), GTK_WIDGET(ctx->fetch));
	gtk_box_append(GTK_BOX(box), modes);

	btn_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	search = gtk_button_new_with_label("Search");
	gtk_widget_add_css_class(search, "suggested-action");
	g_signal_connect(search, "clicked", G_CALLBACK(on_rpt_search), ctx);
	add = gtk_button_new_with_label("Add selected");
	g_signal_connect(add, "clicked", G_CALLBACK(on_rpt_add_selected), ctx);
	gtk_box_append(GTK_BOX(btn_row), search);
	gtk_box_append(GTK_BOX(btn_row), add);
	gtk_box_append(GTK_BOX(box), btn_row);

	ctx->status = GTK_LABEL(gtk_label_new(
		"Enter a location and click Search. Repeater data from Hearham.com."));
	gtk_label_set_wrap(ctx->status, TRUE);
	gtk_widget_set_halign(GTK_WIDGET(ctx->status), GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(box), GTK_WIDGET(ctx->status));

	scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	ctx->results = GTK_LIST_BOX(gtk_list_box_new());
	gtk_list_box_set_selection_mode(ctx->results, GTK_SELECTION_NONE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),
				      GTK_WIDGET(ctx->results));
	gtk_box_append(GTK_BOX(box), scroll);

	gtk_window_present(GTK_WINDOW(win));
}

static void on_add_channel(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	EditCtx *ctx;
	struct cps_channel *list;
	struct cps_channel ch;
	int n, num = 1, max_ch;
	int *used;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->list_channels)
		return;

	max_ch = cps_gtk_is_anytone(st)   ? 4000
		 : cps_gtk_is_tyt(st)     ? 3000
		 : cps_gtk_is_openrtx(st) ? 1024
					  : 198;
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
	if (cps_gtk_is_openrtx(st)) {
		ch.modulation = 1; /* FM */
		ch.tx_power = 1;
	} else {
		ch.modulation = cps_gtk_is_anytone(st) ? 0 : (cps_gtk_is_tyt(st) ? 0 : 1);
		ch.tx_power = cps_gtk_is_anytone(st) ? 2 : (cps_gtk_is_tyt(st) ? 2 : 75);
	}
	ch.timeslot = 1;
	ch.color_code = 1;

	ctx = g_object_get_data(G_OBJECT(st->channels_host), "channel-edit");
	if (ctx) {
		GtkListBox *lbox =
			g_object_get_data(G_OBJECT(st->channels_host), "channel-list");
		if (lbox)
			gtk_list_box_unselect_all(lbox);
		channel_detail_load(ctx, &ch);
		cps_gtk_set_status(st,
				   "New CH%03d pending — edit fields and click Apply to save",
				   ch.number);
		cps_gtk_toast(st, "Channel not saved yet — click Apply");
	} else {
		cps_gtk_toast(st, "Channel editor unavailable — nothing was added");
		cps_gtk_set_status(st, "Add channel failed: editor not ready");
	}
}

static void on_channels_paned_map(GtkWidget *w, gpointer data)
{
	int width;

	(void)data;
	if (g_object_get_data(G_OBJECT(w), "cps-pos-init"))
		return;
	width = gtk_widget_get_width(w);
	if (width < 100)
		return;
	gtk_paned_set_position(GTK_PANED(w),
			       MAX(width - CPS_CH_EDITOR_WIDTH, 200));
	g_object_set_data(G_OBJECT(w), "cps-pos-init", GINT_TO_POINTER(1));
}

void cps_gtk_channels_reload(AppState *st)
{
	GtkWidget *child;
	GtkWidget *scroller, *list, *toolbar, *add, *empty, *paned, *right;
	EditCtx *ctx;
	struct cps_channel *channels;
	int n = 0, cap, keep = 0;
	static const CpsGtkCol cols[] = {
		{ "CH", 4, 0.0f, 0 },
		{ "Name", 12, 0.0f, 1 },
		{ "RX MHz", 10, 1.0f, 0 },
		{ "TX MHz", 10, 1.0f, 0 },
		{ "Mode", 7, 0.0f, 0 },
		{ "BW", 3, 0.5f, 0 },
		{ "RX tone", 8, 0.0f, 0 },
		{ "TX tone", 8, 0.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	ctx = g_object_get_data(G_OBJECT(st->channels_host), "channel-edit");
	if (ctx && ctx->loaded)
		keep = ctx->ch.number;

	while ((child = gtk_widget_get_first_child(st->channels_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->channels_host), child);
	g_object_set_data(G_OBJECT(st->channels_host), "channel-edit", NULL);
	g_object_set_data(G_OBJECT(st->channels_host), "channel-list", NULL);

	if (!st->session || !st->session->backend || !st->session->backend->list_channels) {
		empty = gtk_label_new("Open a codeplug or read from a radio to begin.");
		gtk_label_set_justify(GTK_LABEL(empty), GTK_JUSTIFY_CENTER);
		gtk_widget_set_vexpand(empty, TRUE);
		gtk_box_append(GTK_BOX(st->channels_host), empty);
		return;
	}

	cap = cps_gtk_is_anytone(st) ? 4000 : 3000;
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
	if (st->session->backend->put_channel) {
		GtkWidget *imp = gtk_button_new_with_label("Import repeaters…");
		g_signal_connect(imp, "clicked", G_CALLBACK(on_import_repeaters), st);
		gtk_box_append(GTK_BOX(toolbar), imp);
	}
	{
		GtkWidget *up = gtk_button_new_with_label("Move up");
		GtkWidget *down = gtk_button_new_with_label("Move down");
		GtkWidget *hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_channel_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_channel_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[64];
		snprintf(summary, sizeof(summary), "%d channel%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(toolbar),
			       gtk_label_new("No programmed channels — click Add channel."));
	gtk_box_append(GTK_BOX(st->channels_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), TRUE);
	/* Editor stays at form width; channel list takes the leftover space. */
	gtk_paned_set_resize_end_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_channels_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->channels_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_widget_set_hexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 280, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->channels_host), "channel-list", list);
	if (st->session->backend->put_channel && st->session->backend->get_channel)
		channel_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_channel_editor(st);
	g_object_set_data_full(G_OBJECT(st->channels_host), "channel-edit", ctx, free_edit_ctx);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, FALSE);
	gtk_widget_set_halign(right, GTK_ALIGN_START);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_widget_set_size_request(right, CPS_CH_EDITOR_WIDTH, -1);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail_scroll);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	g_signal_connect(list, "row-selected", G_CALLBACK(on_channel_selected), ctx);

	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_channel *copy = g_memdup2(&channels[i], sizeof(channels[i]));
		char chnum[8], rx[32], tx[32], rxt[24], txt[24];
		char mode[16];
		const char *cells[8];
		GtkWidget *row;

		snprintf(chnum, sizeof(chnum), "%03d", channels[i].number);
		format_mhz(channels[i].rx_hz, rx, sizeof(rx));
		format_mhz(channels[i].tx_hz, tx, sizeof(tx));
		format_tone(channels[i].rx_tone, rxt, sizeof(rxt));
		format_tone(channels[i].tx_tone, txt, sizeof(txt));
		snprintf(mode, sizeof(mode), "%s", mod_name(st, channels[i].modulation));

		cells[0] = chnum;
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
		if (st->session->backend->put_channel && st->session->backend->get_channel)
			channel_row_enable_drag(row);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	g_free(channels);

	if (keep > 0)
		select_channel_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *c;
		for (c = gtk_widget_get_first_child(list); c; c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_LIST_BOX_ROW(c) && g_object_get_data(G_OBJECT(c), "channel")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list), GTK_LIST_BOX_ROW(c));
				break;
			}
		}
	}
}

void cps_gtk_channels_build(AppState *st)
{
	st->channels_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->channels_host, TRUE);
	gtk_widget_set_vexpand(st->channels_host, TRUE);
	cps_gtk_channels_reload(st);
}
