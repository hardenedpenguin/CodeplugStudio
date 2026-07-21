#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	int number;
	char name[32];
} ScanChanInfo;

typedef struct {
	AppState *st;
	struct cps_scan_list scan;
	GtkWindow *dialog;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members;
	ScanChanInfo *chans;
	int nchans;
} ScanEdit;

static void clear_list_box(GtkListBox *box)
{
	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(GTK_WIDGET(box))) != NULL)
		gtk_list_box_remove(box, child);
}

static void append_chan_row(GtkListBox *box, int number, const char *name)
{
	char line[64];
	GtkWidget *row, *label;

	snprintf(line, sizeof(line), "#%04d  %s", number, name && name[0] ? name : "(unnamed)");
	row = gtk_list_box_row_new();
	label = gtk_label_new(line);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	g_object_set_data(G_OBJECT(row), "ch-number", GINT_TO_POINTER(number));
	gtk_list_box_append(box, row);
}

static int row_ch_number(GtkListBoxRow *row)
{
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "ch-number"));
}

static int member_contains(ScanEdit *ctx, int number)
{
	GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
	while (child) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_ch_number(GTK_LIST_BOX_ROW(child)) == number)
			return 1;
		child = gtk_widget_get_next_sibling(child);
	}
	return 0;
}

static const char *chan_name(ScanEdit *ctx, int number)
{
	for (int i = 0; i < ctx->nchans; i++) {
		if (ctx->chans[i].number == number)
			return ctx->chans[i].name;
	}
	return "";
}

static void rebuild_available(ScanEdit *ctx)
{
	clear_list_box(ctx->available);
	for (int i = 0; i < ctx->nchans; i++) {
		if (!member_contains(ctx, ctx->chans[i].number))
			append_chan_row(ctx->available, ctx->chans[i].number,
					ctx->chans[i].name);
	}
}

static void on_scan_add(GtkButton *btn, gpointer data)
{
	ScanEdit *ctx = data;
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->available);
	int num;
	(void)btn;
	if (!row)
		return;
	num = row_ch_number(row);
	if (member_contains(ctx, num))
		return;
	{
		int count = 0;
		GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
		while (c) {
			if (GTK_IS_LIST_BOX_ROW(c))
				count++;
			c = gtk_widget_get_next_sibling(c);
		}
		if (count >= CPS_MAX_SCAN_MEMBERS) {
			cps_gtk_toast(ctx->st, "Scan list is full (50 members)");
			return;
		}
	}
	append_chan_row(ctx->members, num, chan_name(ctx, num));
	rebuild_available(ctx);
}

static void on_scan_remove(GtkButton *btn, gpointer data)
{
	ScanEdit *ctx = data;
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->members);
	(void)btn;
	if (!row)
		return;
	gtk_list_box_remove(ctx->members, GTK_WIDGET(row));
	rebuild_available(ctx);
}

static void collect_members(ScanEdit *ctx, struct cps_scan_list *sl)
{
	GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
	sl->nmembers = 0;
	while (child && sl->nmembers < CPS_MAX_SCAN_MEMBERS) {
		if (GTK_IS_LIST_BOX_ROW(child)) {
			int n = row_ch_number(GTK_LIST_BOX_ROW(child));
			if (n >= 1)
				sl->members[sl->nmembers++] = n;
		}
		child = gtk_widget_get_next_sibling(child);
	}
}

static void on_scan_save(GtkButton *btn, gpointer data)
{
	ScanEdit *ctx = data;
	struct cps_scan_list sl = ctx->scan;
	(void)btn;

	snprintf(sl.name, sizeof(sl.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &sl);

	if (!ctx->st->session->backend->put_scan_list ||
	    ctx->st->session->backend->put_scan_list(ctx->st->session, &sl) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save scan list");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_scan_lists_reload(ctx->st);
}

static void free_scan_edit(gpointer data, GObject *obj)
{
	ScanEdit *ctx = data;
	(void)obj;
	g_free(ctx->chans);
	g_free(ctx);
}

static void open_scan_dialog(AppState *st, const struct cps_scan_list *sl, int is_new)
{
	ScanEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	GtkWidget *lists, *avail_box, *mem_box, *mid, *add_btn, *rem_btn;
	GtkWidget *avail_scroll, *mem_scroll;
	struct cps_channel *chs;
	char title[48];
	int nch, cap = 4096;
	int row = 0;

	ctx->st = st;
	ctx->scan = *sl;

	chs = g_new0(struct cps_channel, (gsize)cap);
	nch = 0;
	if (st->session->backend->list_channels)
		nch = st->session->backend->list_channels(st->session, chs, (size_t)cap);
	if (nch < 0)
		nch = 0;
	ctx->nchans = nch;
	ctx->chans = g_new0(ScanChanInfo, (gsize)(nch > 0 ? nch : 1));
	for (int i = 0; i < nch; i++) {
		ctx->chans[i].number = chs[i].number;
		snprintf(ctx->chans[i].name, sizeof(ctx->chans[i].name), "%s", chs[i].name);
	}
	g_free(chs);

	snprintf(title, sizeof(title), "%s scan list %d", is_new ? "Add" : "Edit",
		 sl->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 640, 480);
	g_object_weak_ref(G_OBJECT(dialog), free_scan_edit, ctx);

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

	{
		GtkWidget *l = gtk_label_new("Name");
		gtk_widget_set_halign(l, GTK_ALIGN_END);
		gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
		ctx->name = GTK_ENTRY(gtk_entry_new());
		gtk_editable_set_text(GTK_EDITABLE(ctx->name), sl->name);
		gtk_entry_set_max_length(ctx->name, 16);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->name), 1, row, 1, 1);
	}

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(box), lists);

	avail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(avail_box, TRUE);
	gtk_widget_set_vexpand(avail_box, TRUE);
	gtk_box_append(GTK_BOX(avail_box), gtk_label_new("Available"));
	avail_scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(avail_scroll, TRUE);
	gtk_widget_set_size_request(avail_scroll, 220, 280);
	ctx->available = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->available), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->available, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(avail_scroll),
				      GTK_WIDGET(ctx->available));
	gtk_box_append(GTK_BOX(avail_box), avail_scroll);
	gtk_box_append(GTK_BOX(lists), avail_box);

	mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_valign(mid, GTK_ALIGN_CENTER);
	add_btn = gtk_button_new_with_label("Add →");
	rem_btn = gtk_button_new_with_label("← Remove");
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_scan_add), ctx);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_scan_remove), ctx);
	gtk_box_append(GTK_BOX(mid), add_btn);
	gtk_box_append(GTK_BOX(mid), rem_btn);
	gtk_box_append(GTK_BOX(lists), mid);

	mem_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(mem_box, TRUE);
	gtk_widget_set_vexpand(mem_box, TRUE);
	gtk_box_append(GTK_BOX(mem_box), gtk_label_new("Members"));
	mem_scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(mem_scroll, TRUE);
	gtk_widget_set_size_request(mem_scroll, 220, 280);
	ctx->members = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->members), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->members, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(mem_scroll),
				      GTK_WIDGET(ctx->members));
	gtk_box_append(GTK_BOX(mem_box), mem_scroll);
	gtk_box_append(GTK_BOX(lists), mem_box);

	for (int i = 0; i < sl->nmembers && i < CPS_MAX_SCAN_MEMBERS; i++) {
		int num = sl->members[i];
		if (num >= 1)
			append_chan_row(ctx->members, num, chan_name(ctx, num));
	}
	rebuild_available(ctx);

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	cancel = gtk_button_new_with_label("Cancel");
	save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_scan_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_scan_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	struct cps_scan_list *sl;
	(void)box;
	if (!row)
		return;
	sl = g_object_get_data(G_OBJECT(row), "scan-list");
	if (sl)
		open_scan_dialog(data, sl, 0);
}

static void on_add_scan(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	struct cps_scan_list *list;
	struct cps_scan_list sl;
	int n, num = 1;
	int slot_used[251];
	const int max_lists = 250;
	(void)btn;

	if (!st->session || !st->session->backend->list_scan_lists ||
	    !st->session->backend->put_scan_list)
		return;

	list = g_new0(struct cps_scan_list, (gsize)max_lists);
	n = st->session->backend->list_scan_lists(st->session, list, (size_t)max_lists);
	if (n < 0)
		n = 0;
	memset(slot_used, 0, sizeof(slot_used));
	for (int i = 0; i < n; i++) {
		if (list[i].number >= 1 && list[i].number <= 250)
			slot_used[list[i].number] = 1;
	}
	g_free(list);
	while (num <= 250 && slot_used[num])
		num++;
	if (num > 250) {
		cps_gtk_toast(st, "No free scan list slots");
		return;
	}
	memset(&sl, 0, sizeof(sl));
	sl.number = num;
	snprintf(sl.name, sizeof(sl.name), "Scan %d", num);
	open_scan_dialog(st, &sl, 1);
}

void cps_gtk_scan_lists_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add;
	struct cps_scan_list *scans;
	int n, cap = 256;

	while ((child = gtk_widget_get_first_child(st->scan_lists_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->scan_lists_host), child);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_scan_lists) {
		gtk_box_append(GTK_BOX(st->scan_lists_host),
			       gtk_label_new("Scan lists are available for AnyTone codeplugs."));
		return;
	}

	scans = g_new0(struct cps_scan_list, (gsize)cap);
	n = st->session->backend->list_scan_lists(st->session, scans, (size_t)cap);
	if (n < 0) {
		g_free(scans);
		gtk_box_append(GTK_BOX(st->scan_lists_host),
			       gtk_label_new("Could not load scan lists."));
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	if (st->session->backend->put_scan_list) {
		add = gtk_button_new_with_label("Add scan list");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_scan), st);
		gtk_box_append(GTK_BOX(toolbar), add);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d scan list%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->scan_lists_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	if (st->session->backend->put_scan_list)
		g_signal_connect(list, "row-activated", G_CALLBACK(on_scan_row), st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

	{
		static const CpsGtkCol cols[] = {
			{ "#", 4, 0.0f, 0 },
			{ "Name", 16, 0.0f, 1 },
			{ "Members", 10, 1.0f, 0 },
		};
		const int ncols = (int)G_N_ELEMENTS(cols);
		cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

		for (int i = 0; i < n; i++) {
			struct cps_scan_list *copy = g_memdup2(&scans[i], sizeof(scans[i]));
			char num[8], count[16];
			const char *cells[3];
			GtkWidget *row;

			snprintf(num, sizeof(num), "%03d", scans[i].number);
			snprintf(count, sizeof(count), "%d", scans[i].nmembers);
			cells[0] = num;
			cells[1] = scans[i].name[0] ? scans[i].name : "(unnamed)";
			cells[2] = count;

			row = gtk_list_box_row_new();
			gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
						  cps_gtk_table_row(cols, cells, ncols, 0));
			g_object_set_data_full(G_OBJECT(row), "scan-list", copy, g_free);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(scans);
	if (n == 0)
		gtk_box_append(GTK_BOX(st->scan_lists_host),
			       gtk_label_new("No scan lists programmed."));
	gtk_box_append(GTK_BOX(st->scan_lists_host), scroller);
}

void cps_gtk_scan_lists_build(AppState *st)
{
	st->scan_lists_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->scan_lists_host, TRUE);
	gtk_widget_set_vexpand(st->scan_lists_host, TRUE);
	cps_gtk_scan_lists_reload(st);
}
