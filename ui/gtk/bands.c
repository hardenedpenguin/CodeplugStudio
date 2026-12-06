#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	AppState *st;
	struct cps_band_plan plan;
	GtkWindow *dialog;
	GtkEntry *start;
	GtkEntry *end;
	GtkSpinButton *power;
	GtkCheckButton *tx;
	GtkCheckButton *wrap;
} BandEdit;

typedef struct {
	AppState *st;
	struct cps_scan_preset preset;
	GtkWindow *dialog;
	GtkEntry *label;
	GtkEntry *start;
	GtkSpinButton *range;
	GtkEntry *step;
	GtkSpinButton *resume;
	GtkSpinButton *persist;
	GtkSpinButton *modulation;
	GtkSpinButton *ultrascan;
} ScanPresetEdit;

static void format_mhz(uint32_t hz, char *buf, size_t n)
{
	snprintf(buf, n, "%.5f", hz / 1000000.0);
}

static uint32_t parse_mhz(const char *s)
{
	double mhz = 0;
	if (!s || !*s || sscanf(s, "%lf", &mhz) != 1 || mhz < 0)
		return 0;
	return (uint32_t)(mhz * 1000000.0 + 0.5);
}

static void on_band_save(GtkButton *btn, gpointer data)
{
	BandEdit *ctx = data;
	struct cps_band_plan p = ctx->plan;
	(void)btn;

	p.start_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->start)));
	p.end_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->end)));
	p.max_power = (uint8_t)gtk_spin_button_get_value_as_int(ctx->power);
	p.tx_allowed = gtk_check_button_get_active(ctx->tx) ? 1 : 0;
	p.wrap = gtk_check_button_get_active(ctx->wrap) ? 1 : 0;
	p.empty = (p.start_hz == 0 && p.end_hz == 0);

	if (!ctx->st->session->backend->put_band_plan ||
	    ctx->st->session->backend->put_band_plan(ctx->st->session, &p) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save band plan");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_bands_reload(ctx->st);
}

static void free_band_edit(gpointer data, GObject *obj)
{
	(void)obj;
	g_free(data);
}

static void open_band_dialog(AppState *st, const struct cps_band_plan *plan)
{
	BandEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid;
	char title[48], buf[32];
	int row = 0;

	ctx->st = st;
	ctx->plan = *plan;
	snprintf(title, sizeof(title), "Band plan %d", plan->index);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	g_object_weak_ref(G_OBJECT(dialog), free_band_edit, ctx);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(box, 16);
	gtk_widget_set_margin_bottom(box, 16);
	gtk_widget_set_margin_start(box, 16);
	gtk_widget_set_margin_end(box, 16);
	gtk_window_set_child(GTK_WINDOW(dialog), box);
	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(box), grid);

#define ROW(l, w)                                                              \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(l);                              \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_grid_attach(GTK_GRID(grid), w, 1, row, 1, 1);             \
		row++;                                                         \
	} while (0)

	ctx->start = GTK_ENTRY(gtk_entry_new());
	format_mhz(plan->start_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->start), buf);
	ROW("Start MHz", GTK_WIDGET(ctx->start));
	ctx->end = GTK_ENTRY(gtk_entry_new());
	format_mhz(plan->end_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->end), buf);
	ROW("End MHz", GTK_WIDGET(ctx->end));
	ctx->power = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 255, 1));
	gtk_spin_button_set_value(ctx->power, plan->max_power);
	ROW("Max power", GTK_WIDGET(ctx->power));
	ctx->tx = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("TX allowed"));
	gtk_check_button_set_active(ctx->tx, plan->tx_allowed);
	ROW("", GTK_WIDGET(ctx->tx));
	ctx->wrap = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Wrap"));
	gtk_check_button_set_active(ctx->wrap, plan->wrap);
	ROW("", GTK_WIDGET(ctx->wrap));
#undef ROW

	GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *cancel = gtk_button_new_with_label("Cancel");
	GtkWidget *save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_band_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_band_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	AppState *st = data;
	struct cps_band_plan *p;
	(void)box;
	if (!row)
		return;
	p = g_object_get_data(G_OBJECT(row), "plan");
	if (p)
		open_band_dialog(st, p);
}

static void on_scan_preset_save(GtkButton *btn, gpointer data)
{
	ScanPresetEdit *ctx = data;
	struct cps_scan_preset p = ctx->preset;
	const char *lab;
	(void)btn;

	lab = gtk_editable_get_text(GTK_EDITABLE(ctx->label));
	snprintf(p.label, sizeof(p.label), "%s", lab ? lab : "");
	p.start_hz = parse_mhz(gtk_editable_get_text(GTK_EDITABLE(ctx->start)));
	p.range_10khz = (uint16_t)gtk_spin_button_get_value_as_int(ctx->range);
	{
		const char *step_txt = gtk_editable_get_text(GTK_EDITABLE(ctx->step));
		double v = 0;
		if (step_txt && sscanf(step_txt, "%lf", &v) == 1) {
			if (v >= 100.0)
				p.step_hz = (uint32_t)(v + 0.5); /* Hz */
			else
				p.step_hz = (uint32_t)(v * 1000000.0 + 0.5); /* MHz */
		}
	}
	p.resume = (uint8_t)gtk_spin_button_get_value_as_int(ctx->resume);
	p.persist = (uint8_t)gtk_spin_button_get_value_as_int(ctx->persist);
	p.modulation = (uint8_t)gtk_spin_button_get_value_as_int(ctx->modulation);
	p.ultrascan = (uint8_t)gtk_spin_button_get_value_as_int(ctx->ultrascan);
	p.empty = (p.start_hz == 0);

	if (!ctx->st->session->backend->put_scan_preset ||
	    ctx->st->session->backend->put_scan_preset(ctx->st->session, &p) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save scan preset");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_bands_reload(ctx->st);
}

static void free_scan_preset_edit(gpointer data, GObject *obj)
{
	(void)obj;
	g_free(data);
}

static void open_scan_preset_dialog(AppState *st, const struct cps_scan_preset *preset)
{
	ScanPresetEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	char title[48], buf[32];
	int row = 0;

	ctx->st = st;
	ctx->preset = *preset;
	snprintf(title, sizeof(title), "Scan preset %d", preset->index);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	g_object_weak_ref(G_OBJECT(dialog), free_scan_preset_edit, ctx);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(box, 16);
	gtk_widget_set_margin_bottom(box, 16);
	gtk_widget_set_margin_start(box, 16);
	gtk_widget_set_margin_end(box, 16);
	gtk_window_set_child(GTK_WINDOW(dialog), box);
	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(box), grid);

#define ROW(l, w)                                                              \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(l);                              \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_grid_attach(GTK_GRID(grid), w, 1, row, 1, 1);             \
		row++;                                                         \
	} while (0)

	ctx->label = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_max_length(ctx->label, 9);
	gtk_editable_set_text(GTK_EDITABLE(ctx->label), preset->label);
	ROW("Label", GTK_WIDGET(ctx->label));
	ctx->start = GTK_ENTRY(gtk_entry_new());
	format_mhz(preset->start_hz, buf, sizeof(buf));
	gtk_editable_set_text(GTK_EDITABLE(ctx->start), buf);
	ROW("Start MHz", GTK_WIDGET(ctx->start));
	ctx->range = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 65535, 1));
	gtk_spin_button_set_value(ctx->range, preset->range_10khz);
	ROW("Range (×10 kHz)", GTK_WIDGET(ctx->range));
	ctx->step = GTK_ENTRY(gtk_entry_new());
	if (preset->step_hz >= 100000)
		format_mhz(preset->step_hz, buf, sizeof(buf));
	else
		snprintf(buf, sizeof(buf), "%u", preset->step_hz);
	gtk_editable_set_text(GTK_EDITABLE(ctx->step), buf);
	ROW("Step (Hz or MHz)", GTK_WIDGET(ctx->step));
	ctx->resume = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 255, 1));
	gtk_spin_button_set_value(ctx->resume, preset->resume);
	ROW("Resume", GTK_WIDGET(ctx->resume));
	ctx->persist = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 255, 1));
	gtk_spin_button_set_value(ctx->persist, preset->persist);
	ROW("Persist", GTK_WIDGET(ctx->persist));
	ctx->modulation = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 3, 1));
	gtk_spin_button_set_value(ctx->modulation, preset->modulation);
	ROW("Modulation", GTK_WIDGET(ctx->modulation));
	ctx->ultrascan = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 63, 1));
	gtk_spin_button_set_value(ctx->ultrascan, preset->ultrascan);
	ROW("Ultrascan", GTK_WIDGET(ctx->ultrascan));
#undef ROW

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	cancel = gtk_button_new_with_label("Cancel");
	save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_scan_preset_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_scan_preset_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	AppState *st = data;
	struct cps_scan_preset *p;
	(void)box;
	if (!row)
		return;
	p = g_object_get_data(G_OBJECT(row), "scan-preset");
	if (p)
		open_scan_preset_dialog(st, p);
}

static GtkWidget *build_band_plans_list(AppState *st)
{
	GtkWidget *scroller, *list;
	struct cps_band_plan plans[32];
	int n;
	static const CpsGtkCol cols[] = {
		{ "#", 4, 0.0f, 0 },
		{ "Start MHz", 11, 1.0f, 0 },
		{ "End MHz", 11, 1.0f, 0 },
		{ "Power", 6, 1.0f, 0 },
		{ "TX", 8, 0.0f, 0 },
		{ "Wrap", 6, 0.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	n = st->session->backend->list_band_plans(st->session, plans, 32);
	if (n < 0)
		return gtk_label_new("Could not load band plans.");

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	g_signal_connect(list, "row-activated", G_CALLBACK(on_band_row), st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_band_plan *copy = g_memdup2(&plans[i], sizeof(plans[i]));
		char idx[8], start[32], end[32], pwr[8];
		const char *cells[6];
		GtkWidget *row;

		snprintf(idx, sizeof(idx), "%02d", plans[i].index);
		if (plans[i].empty) {
			cells[0] = idx;
			cells[1] = "(empty)";
			cells[2] = "";
			cells[3] = "";
			cells[4] = "";
			cells[5] = "";
		} else {
			format_mhz(plans[i].start_hz, start, sizeof(start));
			format_mhz(plans[i].end_hz, end, sizeof(end));
			snprintf(pwr, sizeof(pwr), "%u", plans[i].max_power);
			cells[0] = idx;
			cells[1] = start;
			cells[2] = end;
			cells[3] = pwr;
			cells[4] = plans[i].tx_allowed ? "TX" : "RX-only";
			cells[5] = plans[i].wrap ? "Yes" : "—";
		}

		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
					  cps_gtk_table_row(cols, cells, ncols, 0));
		g_object_set_data_full(G_OBJECT(row), "plan", copy, g_free);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	return scroller;
}

static GtkWidget *build_scan_presets_list(AppState *st)
{
	GtkWidget *scroller, *list;
	struct cps_scan_preset presets[32];
	int n;
	static const CpsGtkCol cols[] = {
		{ "#", 4, 0.0f, 0 },
		{ "Label", 12, 1.0f, 0 },
		{ "Start MHz", 11, 1.0f, 0 },
		{ "Range", 8, 1.0f, 0 },
		{ "Step Hz", 10, 1.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	if (!st->session->backend->list_scan_presets)
		return gtk_label_new("Scan presets are not available.");
	n = st->session->backend->list_scan_presets(st->session, presets, 32);
	if (n < 0)
		return gtk_label_new("Could not load scan presets.");

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	g_signal_connect(list, "row-activated", G_CALLBACK(on_scan_preset_row), st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_scan_preset *copy = g_memdup2(&presets[i], sizeof(presets[i]));
		char idx[8], start[32], range[16], step[16];
		const char *cells[5];
		GtkWidget *row;

		snprintf(idx, sizeof(idx), "%02d", presets[i].index);
		if (presets[i].empty) {
			cells[0] = idx;
			cells[1] = "(empty)";
			cells[2] = "";
			cells[3] = "";
			cells[4] = "";
		} else {
			format_mhz(presets[i].start_hz, start, sizeof(start));
			snprintf(range, sizeof(range), "%u", presets[i].range_10khz);
			snprintf(step, sizeof(step), "%u", presets[i].step_hz);
			cells[0] = idx;
			cells[1] = presets[i].label[0] ? presets[i].label : "—";
			cells[2] = start;
			cells[3] = range;
			cells[4] = step;
		}

		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
					  cps_gtk_table_row(cols, cells, ncols, 0));
		g_object_set_data_full(G_OBJECT(row), "scan-preset", copy, g_free);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	return scroller;
}

void cps_gtk_bands_reload(AppState *st)
{
	GtkWidget *child;

	while ((child = gtk_widget_get_first_child(st->bands_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->bands_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->list_band_plans) {
		gtk_box_append(GTK_BOX(st->bands_host),
			       gtk_label_new("Band plans are available for nicFW codeplugs."));
		return;
	}

	if (st->session->backend->list_scan_presets) {
		GtkWidget *nb = gtk_notebook_new();
		gtk_widget_set_vexpand(nb, TRUE);
		gtk_notebook_append_page(GTK_NOTEBOOK(nb), build_band_plans_list(st),
					 gtk_label_new("Band plans"));
		gtk_notebook_append_page(GTK_NOTEBOOK(nb), build_scan_presets_list(st),
					 gtk_label_new("Scan presets"));
		gtk_box_append(GTK_BOX(st->bands_host), nb);
	} else {
		gtk_box_append(GTK_BOX(st->bands_host), build_band_plans_list(st));
	}
}

void cps_gtk_bands_build(AppState *st)
{
	st->bands_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->bands_host, TRUE);
	gtk_widget_set_vexpand(st->bands_host, TRUE);
	cps_gtk_bands_reload(st);
}
