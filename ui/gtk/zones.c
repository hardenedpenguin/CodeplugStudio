#include "app.h"
#include "table.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	int number; /* 1-based */
	char name[32];
} ZoneChanInfo;

typedef struct {
	AppState *st;
	struct cps_zone zone;
	GtkWindow *dialog;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members;
	ZoneChanInfo *chans;
	int nchans;
} ZoneEdit;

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

static int member_contains(ZoneEdit *ctx, int number)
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

static const char *chan_name(ZoneEdit *ctx, int number)
{
	for (int i = 0; i < ctx->nchans; i++) {
		if (ctx->chans[i].number == number)
			return ctx->chans[i].name;
	}
	return "";
}

static void rebuild_available(ZoneEdit *ctx)
{
	clear_list_box(ctx->available);
	for (int i = 0; i < ctx->nchans; i++) {
		if (!member_contains(ctx, ctx->chans[i].number))
			append_chan_row(ctx->available, ctx->chans[i].number,
					ctx->chans[i].name);
	}
}

static void on_zone_add(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->available);
	int num;
	(void)btn;
	if (!row)
		return;
	num = row_ch_number(row);
	if (member_contains(ctx, num))
		return;
	append_chan_row(ctx->members, num, chan_name(ctx, num));
	rebuild_available(ctx);
}

static void on_zone_remove(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->members);
	(void)btn;
	if (!row)
		return;
	gtk_list_box_remove(ctx->members, GTK_WIDGET(row));
	rebuild_available(ctx);
}

static void on_zone_member_move(ZoneEdit *ctx, int delta)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->members);
	int nums[CPS_MAX_ZONE_CHANNELS];
	int n = 0, idx = -1, sel_num = 0;
	GtkWidget *child;

	if (!row)
		return;

	for (child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		nums[n] = row_ch_number(GTK_LIST_BOX_ROW(child));
		if (GTK_LIST_BOX_ROW(child) == row)
			idx = n;
		n++;
		if (n >= CPS_MAX_ZONE_CHANNELS)
			break;
	}
	if (idx < 0 || idx + delta < 0 || idx + delta >= n)
		return;

	{
		int tmp = nums[idx];
		nums[idx] = nums[idx + delta];
		nums[idx + delta] = tmp;
		sel_num = nums[idx + delta];
	}

	clear_list_box(ctx->members);
	for (int i = 0; i < n; i++)
		append_chan_row(ctx->members, nums[i], chan_name(ctx, nums[i]));

	for (child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_ch_number(GTK_LIST_BOX_ROW(child)) == sel_num) {
			gtk_list_box_select_row(ctx->members, GTK_LIST_BOX_ROW(child));
			break;
		}
	}
}

static void on_zone_member_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_zone_member_move(data, -1);
}

static void on_zone_member_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_zone_member_move(data, 1);
}

static void collect_members(ZoneEdit *ctx, struct cps_zone *z)
{
	GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
	z->nchannels = 0;
	while (child && z->nchannels < CPS_MAX_ZONE_CHANNELS) {
		if (GTK_IS_LIST_BOX_ROW(child)) {
			int n = row_ch_number(GTK_LIST_BOX_ROW(child));
			if (n >= 1)
				z->channels[z->nchannels++] = n;
		}
		child = gtk_widget_get_next_sibling(child);
	}
}

static void on_zone_save(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	struct cps_zone z = ctx->zone;
	(void)btn;

	snprintf(z.name, sizeof(z.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &z);

	if (!ctx->st->session->backend->put_zone ||
	    ctx->st->session->backend->put_zone(ctx->st->session, &z) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save zone");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_zones_reload(ctx->st);
}

static void free_zone_edit(gpointer data, GObject *obj)
{
	ZoneEdit *ctx = data;
	(void)obj;
	g_free(ctx->chans);
	g_free(ctx);
}

static void open_zone_dialog(AppState *st, const struct cps_zone *z, int is_new)
{
	ZoneEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	GtkWidget *lists, *avail_box, *mem_box, *mid, *add_btn, *rem_btn;
	GtkWidget *avail_scroll, *mem_scroll;
	struct cps_channel *chs;
	char title[48];
	int nch, cap = 4096;
	int row = 0;

	ctx->st = st;
	ctx->zone = *z;

	chs = g_new0(struct cps_channel, (gsize)cap);
	nch = 0;
	if (st->session->backend->list_channels)
		nch = st->session->backend->list_channels(st->session, chs, (size_t)cap);
	if (nch < 0)
		nch = 0;
	ctx->nchans = nch;
	ctx->chans = g_new0(ZoneChanInfo, (gsize)(nch > 0 ? nch : 1));
	for (int i = 0; i < nch; i++) {
		ctx->chans[i].number = chs[i].number;
		snprintf(ctx->chans[i].name, sizeof(ctx->chans[i].name), "%s", chs[i].name);
	}
	g_free(chs);

	snprintf(title, sizeof(title), "%s zone %d", is_new ? "Add" : "Edit", z->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 640, 480);
	g_object_weak_ref(G_OBJECT(dialog), free_zone_edit, ctx);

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
		gtk_editable_set_text(GTK_EDITABLE(ctx->name), z->name);
		gtk_entry_set_max_length(ctx->name, 16);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->name), 1, row, 1, 1);
		row++;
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
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), ctx);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_zone_remove), ctx);
	gtk_box_append(GTK_BOX(mid), add_btn);
	gtk_box_append(GTK_BOX(mid), rem_btn);
	gtk_box_append(GTK_BOX(lists), mid);

	mem_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(mem_box, TRUE);
	gtk_widget_set_vexpand(mem_box, TRUE);
	gtk_box_append(GTK_BOX(mem_box), gtk_label_new("In zone (order)"));
	mem_scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(mem_scroll, TRUE);
	gtk_widget_set_size_request(mem_scroll, 220, 280);
	ctx->members = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->members), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->members, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(mem_scroll),
				      GTK_WIDGET(ctx->members));
	gtk_box_append(GTK_BOX(mem_box), mem_scroll);
	{
		GtkWidget *order = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		GtkWidget *up = gtk_button_new_with_label("Move up");
		GtkWidget *down = gtk_button_new_with_label("Move down");
		g_signal_connect(up, "clicked", G_CALLBACK(on_zone_member_up), ctx);
		g_signal_connect(down, "clicked", G_CALLBACK(on_zone_member_down), ctx);
		gtk_box_append(GTK_BOX(order), up);
		gtk_box_append(GTK_BOX(order), down);
		gtk_box_append(GTK_BOX(mem_box), order);
	}
	gtk_box_append(GTK_BOX(lists), mem_box);

	for (int i = 0; i < z->nchannels && i < CPS_MAX_ZONE_CHANNELS; i++) {
		int num = z->channels[i];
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
	g_signal_connect(save, "clicked", G_CALLBACK(on_zone_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_zone_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	struct cps_zone *z;
	(void)box;
	if (!row)
		return;
	z = g_object_get_data(G_OBJECT(row), "zone");
	if (z)
		open_zone_dialog(data, z, 0);
}

static void on_add_zone(GtkButton *btn, gpointer data);

static int swap_zone_slots(AppState *st, int na, int nb)
{
	struct cps_zone a, b;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->get_zone || !be->put_zone)
		return -1;
	if (be->get_zone(st->session, na, &a) != 0)
		return -1;
	if (be->get_zone(st->session, nb, &b) != 0)
		return -1;
	a.number = nb;
	b.number = na;
	if (be->put_zone(st->session, &a) != 0)
		return -1;
	if (be->put_zone(st->session, &b) != 0)
		return -1;
	return 0;
}

static GtkListBoxRow *selected_zone_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "zone"))
		return NULL;
	return row;
}

static void select_zone_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_zone *z;
		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		z = g_object_get_data(G_OBJECT(child), "zone");
		if (z && z->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			gtk_widget_grab_focus(child);
			return;
		}
	}
}

static void on_move_zone(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_zone *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
	if (!list)
		return;
	row = selected_zone_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "zone");
	b = g_object_get_data(G_OBJECT(other), "zone");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_zone_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move zone");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_zones_reload(st);
	list = g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
	if (list)
		select_zone_number(list, nb);
	cps_gtk_set_status(st, "Moved zone %03d ↔ %03d", na, nb);
}

static void on_zone_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_zone(data, -1);
}

static void on_zone_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_zone(data, 1);
}

static void on_add_zone(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	struct cps_zone *list;
	struct cps_zone z;
	int n, num = 1;
	int slot_used[251];
	const int max_zones = 250;
	(void)btn;

	if (!st->session || !st->session->backend->list_zones ||
	    !st->session->backend->put_zone)
		return;

	list = g_new0(struct cps_zone, (gsize)max_zones);
	n = st->session->backend->list_zones(st->session, list, (size_t)max_zones);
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
		cps_gtk_toast(st, "No free zone slots");
		return;
	}
	memset(&z, 0, sizeof(z));
	z.number = num;
	snprintf(z.name, sizeof(z.name), "Zone %d", num);
	open_zone_dialog(st, &z, 1);
}

void cps_gtk_zones_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add;
	struct cps_zone *zones;
	int n, cap = 256;

	while ((child = gtk_widget_get_first_child(st->zones_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->zones_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->list_zones) {
		gtk_box_append(GTK_BOX(st->zones_host),
			       gtk_label_new("Zones are available for AnyTone codeplugs."));
		return;
	}

	zones = g_new0(struct cps_zone, (gsize)cap);
	n = st->session->backend->list_zones(st->session, zones, (size_t)cap);
	if (n < 0) {
		g_free(zones);
		gtk_box_append(GTK_BOX(st->zones_host),
			       gtk_label_new("Could not load zones."));
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	if (st->session->backend->put_zone) {
		add = gtk_button_new_with_label("Add zone");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_zone), st);
		gtk_box_append(GTK_BOX(toolbar), add);
	}
	{
		GtkWidget *up = gtk_button_new_with_label("Move up");
		GtkWidget *down = gtk_button_new_with_label("Move down");
		g_signal_connect(up, "clicked", G_CALLBACK(on_zone_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_zone_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d zone%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->zones_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	if (st->session->backend->put_zone)
		g_signal_connect(list, "row-activated", G_CALLBACK(on_zone_row), st);
	g_object_set_data(G_OBJECT(st->zones_host), "zone-list", list);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

	{
		static const CpsGtkCol cols[] = {
			{ "#", 4, 0.0f, 0 },
			{ "Name", 16, 0.0f, 1 },
			{ "Channels", 10, 1.0f, 0 },
		};
		const int ncols = (int)G_N_ELEMENTS(cols);
		cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

		for (int i = 0; i < n; i++) {
			struct cps_zone *copy = g_memdup2(&zones[i], sizeof(zones[i]));
			char num[8], count[16];
			const char *cells[3];
			GtkWidget *row;

			snprintf(num, sizeof(num), "%03d", zones[i].number);
			snprintf(count, sizeof(count), "%d", zones[i].nchannels);
			cells[0] = num;
			cells[1] = zones[i].name[0] ? zones[i].name : "(unnamed)";
			cells[2] = count;

			row = gtk_list_box_row_new();
			gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
						  cps_gtk_table_row(cols, cells, ncols, 0));
			g_object_set_data_full(G_OBJECT(row), "zone", copy, g_free);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(zones);
	if (n == 0)
		gtk_box_append(GTK_BOX(st->zones_host), gtk_label_new("No zones programmed."));
	gtk_box_append(GTK_BOX(st->zones_host), scroller);
}

void cps_gtk_zones_build(AppState *st)
{
	st->zones_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->zones_host, TRUE);
	gtk_widget_set_vexpand(st->zones_host, TRUE);
	cps_gtk_zones_reload(st);
}
