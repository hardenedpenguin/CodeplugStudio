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
	GtkWidget *detail;
	GtkWidget *empty;
	GtkLabel *heading;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members;
	GtkWidget *apply;
	int loaded;
	ScanChanInfo *chans;
	int nchans;
} ScanEdit;

static void scan_detail_clear(ScanEdit *ctx);
static void scan_detail_load(ScanEdit *ctx, const struct cps_scan_list *sl);
static void select_scan_number(GtkListBox *list, int number);

static void clear_list_box(GtkListBox *box)
{
	GtkWidget *child;

	if (!box)
		return;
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
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(label, TRUE);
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
	GtkWidget *child;

	if (!ctx->members)
		return 0;
	child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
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
	GtkListBoxRow *row;
	int num;
	(void)btn;

	if (!ctx->loaded)
		return;
	row = gtk_list_box_get_selected_row(ctx->available);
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
	GtkListBoxRow *row;
	(void)btn;

	if (!ctx->loaded)
		return;
	row = gtk_list_box_get_selected_row(ctx->members);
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

static void on_scan_apply(GtkButton *btn, gpointer data)
{
	ScanEdit *ctx = data;
	struct cps_scan_list sl;
	int keep;
	(void)btn;

	if (!ctx->loaded || !ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->put_scan_list)
		return;

	sl = ctx->scan;
	snprintf(sl.name, sizeof(sl.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &sl);

	if (ctx->st->session->backend->put_scan_list(ctx->st->session, &sl) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save scan list");
		return;
	}
	keep = sl.number;
	cps_gtk_set_dirty(ctx->st, 1);
	cps_gtk_toast(ctx->st, "Scan list saved");
	cps_gtk_scan_lists_reload(ctx->st);
	{
		GtkListBox *list =
			g_object_get_data(G_OBJECT(ctx->st->scan_lists_host), "scan-list");
		if (list)
			select_scan_number(list, keep);
	}
}

static void free_scan_edit(gpointer data)
{
	ScanEdit *ctx = data;

	g_free(ctx->chans);
	g_free(ctx);
}

static void load_channel_catalog(ScanEdit *ctx)
{
	struct cps_channel *chs;
	int nch, cap = 4096;

	g_free(ctx->chans);
	ctx->chans = NULL;
	ctx->nchans = 0;
	if (!ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->list_channels)
		return;

	chs = g_new0(struct cps_channel, (gsize)cap);
	nch = ctx->st->session->backend->list_channels(ctx->st->session, chs, (size_t)cap);
	if (nch < 0)
		nch = 0;
	ctx->nchans = nch;
	ctx->chans = g_new0(ScanChanInfo, (gsize)(nch > 0 ? nch : 1));
	for (int i = 0; i < nch; i++) {
		ctx->chans[i].number = chs[i].number;
		snprintf(ctx->chans[i].name, sizeof(ctx->chans[i].name), "%s", chs[i].name);
	}
	g_free(chs);
}

static void bind_list_scroll(GtkWidget *scroll)
{
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroll), FALSE);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), FALSE);
	gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(scroll), 140);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 120);
}

static void on_master_paned_map(GtkWidget *w, gpointer data)
{
	int width;
	(void)data;

	if (g_object_get_data(G_OBJECT(w), "cps-pos-init"))
		return;
	width = gtk_widget_get_width(w);
	if (width < 100)
		return;
	gtk_paned_set_position(GTK_PANED(w), CLAMP(width * 2 / 5, 240, 380));
	g_object_set_data(G_OBJECT(w), "cps-pos-init", GINT_TO_POINTER(1));
}

static ScanEdit *build_scan_editor(AppState *st)
{
	ScanEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *box, *grid, *lists, *avail_box, *mem_box, *xfer;
	GtkWidget *add_btn, *rem_btn, *avail_scroll, *mem_scroll;
	int row = 0;

	ctx->st = st;
	load_channel_catalog(ctx);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(box, 8);
	gtk_widget_set_margin_end(box, 4);
	gtk_widget_set_hexpand(box, TRUE);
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

	{
		GtkWidget *l = gtk_label_new("Name");
		gtk_widget_set_halign(l, GTK_ALIGN_END);
		gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
		ctx->name = GTK_ENTRY(gtk_entry_new());
		gtk_entry_set_max_length(ctx->name, 16);
		gtk_widget_set_hexpand(GTK_WIDGET(ctx->name), TRUE);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->name), 1, row, 1, 1);
	}

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_widget_set_hexpand(lists, TRUE);
	gtk_box_set_homogeneous(GTK_BOX(lists), TRUE);
	gtk_box_append(GTK_BOX(box), lists);

	avail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(avail_box, TRUE);
	gtk_widget_set_vexpand(avail_box, TRUE);
	gtk_box_append(GTK_BOX(avail_box), gtk_label_new("Available"));
	avail_scroll = gtk_scrolled_window_new();
	bind_list_scroll(avail_scroll);
	ctx->available = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->available), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->available, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(avail_scroll),
				      GTK_WIDGET(ctx->available));
	gtk_box_append(GTK_BOX(avail_box), avail_scroll);
	xfer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	add_btn = gtk_button_new_with_label("Add →");
	rem_btn = gtk_button_new_with_label("← Remove");
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_scan_add), ctx);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_scan_remove), ctx);
	gtk_box_append(GTK_BOX(xfer), add_btn);
	gtk_box_append(GTK_BOX(xfer), rem_btn);
	gtk_box_append(GTK_BOX(avail_box), xfer);
	gtk_box_append(GTK_BOX(lists), avail_box);

	mem_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(mem_box, TRUE);
	gtk_widget_set_vexpand(mem_box, TRUE);
	gtk_box_append(GTK_BOX(mem_box), gtk_label_new("Members"));
	mem_scroll = gtk_scrolled_window_new();
	bind_list_scroll(mem_scroll);
	ctx->members = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->members), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->members, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(mem_scroll),
				      GTK_WIDGET(ctx->members));
	gtk_box_append(GTK_BOX(mem_box), mem_scroll);
	gtk_box_append(GTK_BOX(lists), mem_box);

	ctx->apply = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ctx->apply, "suggested-action");
	gtk_widget_set_halign(ctx->apply, GTK_ALIGN_START);
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_scan_apply), ctx);
	gtk_box_append(GTK_BOX(box), ctx->apply);

	ctx->empty = gtk_label_new("Select a scan list to edit, or add a new one.");
	gtk_widget_set_hexpand(ctx->empty, TRUE);
	gtk_widget_set_vexpand(ctx->empty, TRUE);
	gtk_label_set_justify(GTK_LABEL(ctx->empty), GTK_JUSTIFY_CENTER);
	gtk_widget_set_halign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(ctx->empty, GTK_ALIGN_CENTER);

	scan_detail_clear(ctx);
	return ctx;
}

static void scan_detail_clear(ScanEdit *ctx)
{
	if (!ctx)
		return;
	ctx->loaded = 0;
	memset(&ctx->scan, 0, sizeof(ctx->scan));
	gtk_label_set_text(ctx->heading, "Scan list");
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), "");
	clear_list_box(ctx->members);
	clear_list_box(ctx->available);
	gtk_widget_set_sensitive(ctx->detail, FALSE);
	gtk_widget_set_visible(ctx->empty, TRUE);
	gtk_widget_set_visible(ctx->detail, FALSE);
}

static void scan_detail_load(ScanEdit *ctx, const struct cps_scan_list *sl)
{
	char title[64];

	if (!ctx || !sl)
		return;
	ctx->scan = *sl;
	ctx->loaded = 1;
	snprintf(title, sizeof(title), "Scan list %03d", sl->number);
	gtk_label_set_text(ctx->heading, title);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), sl->name);

	clear_list_box(ctx->members);
	for (int i = 0; i < sl->nmembers && i < CPS_MAX_SCAN_MEMBERS; i++) {
		int num = sl->members[i];
		if (num >= 1)
			append_chan_row(ctx->members, num, chan_name(ctx, num));
	}
	rebuild_available(ctx);

	gtk_widget_set_sensitive(ctx->detail, TRUE);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail, TRUE);
}

static void on_scan_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	ScanEdit *ctx = data;
	struct cps_scan_list *sl;
	(void)box;

	if (!ctx)
		return;
	if (!row) {
		scan_detail_clear(ctx);
		return;
	}
	sl = g_object_get_data(G_OBJECT(row), "scan-list");
	if (sl)
		scan_detail_load(ctx, sl);
	else
		scan_detail_clear(ctx);
}

static void select_scan_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	if (!list || number < 1)
		return;
	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_scan_list *sl;

		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		sl = g_object_get_data(G_OBJECT(child), "scan-list");
		if (sl && sl->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			gtk_widget_grab_focus(child);
			return;
		}
	}
}

static int find_scan(const struct cps_scan_list *list, int n, int number,
		     struct cps_scan_list *out)
{
	for (int i = 0; i < n; i++) {
		if (list[i].number == number) {
			*out = list[i];
			return 0;
		}
	}
	return -1;
}

static int swap_scan_slots(AppState *st, int na, int nb)
{
	struct cps_scan_list *list;
	struct cps_scan_list a, b;
	int n, cap = 256;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->list_scan_lists || !be->put_scan_list)
		return -1;
	list = g_new0(struct cps_scan_list, (gsize)cap);
	n = be->list_scan_lists(st->session, list, (size_t)cap);
	if (n < 0) {
		g_free(list);
		return -1;
	}
	if (find_scan(list, n, na, &a) != 0 || find_scan(list, n, nb, &b) != 0) {
		g_free(list);
		return -1;
	}
	g_free(list);
	a.number = nb;
	b.number = na;
	if (be->put_scan_list(st->session, &a) != 0)
		return -1;
	if (be->put_scan_list(st->session, &b) != 0)
		return -1;
	return 0;
}

static GtkListBoxRow *selected_scan_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "scan-list"))
		return NULL;
	return row;
}

static void on_move_scan(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_scan_list *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-list");
	if (!list)
		return;
	row = selected_scan_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "scan-list");
	b = g_object_get_data(G_OBJECT(other), "scan-list");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_scan_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move scan list");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_scan_lists_reload(st);
	list = g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-list");
	if (list)
		select_scan_number(list, nb);
	cps_gtk_set_status(st, "Moved scan list %03d ↔ %03d", na, nb);
}

static void on_scan_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_scan(data, -1);
}

static void on_scan_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_scan(data, 1);
}

static GdkContentProvider *on_scan_drag_prepare(GtkDragSource *source, double x, double y,
						 gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_scan_list *sl = g_object_get_data(G_OBJECT(widget), "scan-list");
	(void)x;
	(void)y;
	(void)data;

	if (!sl)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, sl->number);
}

static gboolean on_scan_drop(GtkDropTarget *target, const GValue *value, double x, double y,
			     gpointer data)
{
	AppState *st = data;
	GtkListBox *list =
		GTK_LIST_BOX(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target)));
	GtkListBoxRow *dest;
	struct cps_scan_list *dsl;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dsl = g_object_get_data(G_OBJECT(dest), "scan-list");
	if (!dsl)
		return FALSE;
	dest_num = dsl->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_scan_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder scan list");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_scan_lists_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-list");
		if (reloaded)
			select_scan_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved scan list %03d ↔ %03d", src_num, dest_num);
	return TRUE;
}

static void scan_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_scan_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void scan_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_scan_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

static void on_add_scan(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	ScanEdit *ctx;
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

	ctx = g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-edit");
	if (!ctx)
		return;
	{
		GtkListBox *lbox =
			g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-list");
		if (lbox)
			gtk_list_box_unselect_all(lbox);
	}
	scan_detail_load(ctx, &sl);
	cps_gtk_toast(st, "New scan list pending — edit fields and click Apply");
}

void cps_gtk_scan_lists_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add, *paned, *right;
	ScanEdit *ctx;
	struct cps_scan_list *scans;
	int n, cap = 256, keep = 0;

	ctx = g_object_get_data(G_OBJECT(st->scan_lists_host), "scan-edit");
	if (ctx && ctx->loaded)
		keep = ctx->scan.number;

	while ((child = gtk_widget_get_first_child(st->scan_lists_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->scan_lists_host), child);
	g_object_set_data(G_OBJECT(st->scan_lists_host), "scan-edit", NULL);
	g_object_set_data(G_OBJECT(st->scan_lists_host), "scan-list", NULL);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_scan_lists) {
		gtk_box_append(GTK_BOX(st->scan_lists_host),
			       gtk_label_new("Scan lists require a codeplug with scan support."));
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
		GtkWidget *up, *down, *hint;
		add = gtk_button_new_with_label("Add scan list");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_scan), st);
		gtk_box_append(GTK_BOX(toolbar), add);
		up = gtk_button_new_with_label("Move up");
		down = gtk_button_new_with_label("Move down");
		hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_scan_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_scan_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d scan list%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(toolbar),
			       gtk_label_new("No scan lists — click Add scan list."));
	gtk_box_append(GTK_BOX(st->scan_lists_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_resize_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_master_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->scan_lists_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 280, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->scan_lists_host), "scan-list", list);
	if (st->session->backend->put_scan_list)
		scan_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_scan_editor(st);
	g_object_set_data_full(G_OBJECT(st->scan_lists_host), "scan-edit", ctx,
			       free_scan_edit);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	if (st->session->backend->put_scan_list)
		g_signal_connect(list, "row-selected", G_CALLBACK(on_scan_selected), ctx);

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
			if (st->session->backend->put_scan_list)
				scan_row_enable_drag(row);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(scans);

	if (keep > 0)
		select_scan_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *c;
		for (c = gtk_widget_get_first_child(list); c;
		     c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_LIST_BOX_ROW(c) &&
			    g_object_get_data(G_OBJECT(c), "scan-list")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list),
							GTK_LIST_BOX_ROW(c));
				break;
			}
		}
	}
}

void cps_gtk_scan_lists_build(AppState *st)
{
	st->scan_lists_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->scan_lists_host, TRUE);
	gtk_widget_set_vexpand(st->scan_lists_host, TRUE);
	cps_gtk_scan_lists_reload(st);
}
