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
	GtkListBox *members; /* A bank / single membership list */
	GtkListBox *members_b; /* TYT B bank; NULL if unused */
	GtkDropDown *sel_a; /* AnyTone selected VFO A channel */
	GtkDropDown *sel_b;
	int *sel_nums; /* dropdown index → 1-based channel (0 = none) */
	int n_sel;
	int dual_ab; /* TYT A/B membership lists */
	int selected_ab; /* AnyTone home channel pickers */
	ZoneChanInfo *chans;
	int nchans;
} ZoneEdit;

static void rebuild_sel_dropdowns(ZoneEdit *ctx);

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
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	g_object_set_data(G_OBJECT(row), "ch-number", GINT_TO_POINTER(number));
	gtk_list_box_append(box, row);
}

static int row_ch_number(GtkListBoxRow *row)
{
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "ch-number"));
}

static int list_contains(GtkListBox *box, int number)
{
	GtkWidget *child;

	if (!box)
		return 0;
	child = gtk_widget_get_first_child(GTK_WIDGET(box));
	while (child) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_ch_number(GTK_LIST_BOX_ROW(child)) == number)
			return 1;
		child = gtk_widget_get_next_sibling(child);
	}
	return 0;
}

static int member_contains(ZoneEdit *ctx, int number)
{
	return list_contains(ctx->members, number) ||
	       list_contains(ctx->members_b, number);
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
	rebuild_sel_dropdowns(ctx);
}

static void collect_list(GtkListBox *box, int *out, int *nout)
{
	GtkWidget *child;

	*nout = 0;
	if (!box)
		return;
	child = gtk_widget_get_first_child(GTK_WIDGET(box));
	while (child && *nout < CPS_MAX_ZONE_CHANNELS) {
		if (GTK_IS_LIST_BOX_ROW(child)) {
			int n = row_ch_number(GTK_LIST_BOX_ROW(child));
			if (n >= 1)
				out[(*nout)++] = n;
		}
		child = gtk_widget_get_next_sibling(child);
	}
}

static int selected_from_dropdown(ZoneEdit *ctx, GtkDropDown *dd)
{
	guint i;

	if (!dd || !ctx->sel_nums || ctx->n_sel < 1)
		return 0;
	i = gtk_drop_down_get_selected(dd);
	if (i >= (guint)ctx->n_sel)
		return 0;
	return ctx->sel_nums[i];
}

static void rebuild_sel_dropdowns(ZoneEdit *ctx)
{
	GtkStringList *model_a, *model_b;
	int nums[CPS_MAX_ZONE_CHANNELS + 1];
	int mem_n = 0, n, cur_a = 0, cur_b = 0, sel_a = 0, sel_b = 0;
	char line[64];

	if (!ctx->selected_ab || !ctx->sel_a || !ctx->sel_b)
		return;

	cur_a = selected_from_dropdown(ctx, ctx->sel_a);
	cur_b = selected_from_dropdown(ctx, ctx->sel_b);
	if (cur_a == 0)
		cur_a = ctx->zone.channel_a;
	if (cur_b == 0)
		cur_b = ctx->zone.channel_b;

	nums[0] = 0;
	collect_list(ctx->members, nums + 1, &mem_n);
	n = 1 + mem_n;

	g_free(ctx->sel_nums);
	ctx->sel_nums = g_new(int, (gsize)n);
	ctx->n_sel = n;
	memcpy(ctx->sel_nums, nums, (size_t)n * sizeof(int));

	model_a = gtk_string_list_new(NULL);
	model_b = gtk_string_list_new(NULL);
	gtk_string_list_append(model_a, "(none)");
	gtk_string_list_append(model_b, "(none)");
	for (int i = 1; i < n; i++) {
		snprintf(line, sizeof(line), "#%04d  %s", nums[i],
			 chan_name(ctx, nums[i]));
		gtk_string_list_append(model_a, line);
		gtk_string_list_append(model_b, line);
		if (nums[i] == cur_a)
			sel_a = i;
		if (nums[i] == cur_b)
			sel_b = i;
	}
	gtk_drop_down_set_model(ctx->sel_a, G_LIST_MODEL(model_a));
	gtk_drop_down_set_selected(ctx->sel_a, (guint)sel_a);
	gtk_drop_down_set_model(ctx->sel_b, G_LIST_MODEL(model_b));
	gtk_drop_down_set_selected(ctx->sel_b, (guint)sel_b);

	/* Keep sticky defaults until the user has a chance to pick; then follow
	 * the dropdown so removing a member clears an orphaned selection. */
	ctx->zone.channel_a = ctx->sel_nums[sel_a];
	ctx->zone.channel_b = ctx->sel_nums[sel_b];
}

static void on_zone_add_to(ZoneEdit *ctx, GtkListBox *dest)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->available);
	int num;

	if (!row || !dest)
		return;
	num = row_ch_number(row);
	if (member_contains(ctx, num))
		return;
	append_chan_row(dest, num, chan_name(ctx, num));
	rebuild_available(ctx);
}

static void on_zone_add(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	(void)btn;
	on_zone_add_to(ctx, ctx->members);
}

static void on_zone_add_b(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	(void)btn;
	on_zone_add_to(ctx, ctx->members_b);
}

static void on_zone_remove(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	GtkListBoxRow *row;
	(void)btn;

	row = gtk_list_box_get_selected_row(ctx->members);
	if (row) {
		gtk_list_box_remove(ctx->members, GTK_WIDGET(row));
		rebuild_available(ctx);
		return;
	}
	if (ctx->members_b) {
		row = gtk_list_box_get_selected_row(ctx->members_b);
		if (row) {
			gtk_list_box_remove(ctx->members_b, GTK_WIDGET(row));
			rebuild_available(ctx);
		}
	}
}

static void on_zone_member_move(ZoneEdit *ctx, GtkListBox *box, int delta)
{
	GtkListBoxRow *row;
	int nums[CPS_MAX_ZONE_CHANNELS];
	int n = 0, idx = -1, sel_num = 0;
	GtkWidget *child;

	if (!box)
		return;
	row = gtk_list_box_get_selected_row(box);
	if (!row)
		return;

	for (child = gtk_widget_get_first_child(GTK_WIDGET(box)); child;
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

	clear_list_box(box);
	for (int i = 0; i < n; i++)
		append_chan_row(box, nums[i], chan_name(ctx, nums[i]));

	for (child = gtk_widget_get_first_child(GTK_WIDGET(box)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_ch_number(GTK_LIST_BOX_ROW(child)) == sel_num) {
			gtk_list_box_select_row(box, GTK_LIST_BOX_ROW(child));
			break;
		}
	}
	rebuild_sel_dropdowns(ctx);
}

static void on_zone_member_up_box(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	GtkListBox *box = g_object_get_data(G_OBJECT(btn), "member-box");
	on_zone_member_move(ctx, box, -1);
}

static void on_zone_member_down_box(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	GtkListBox *box = g_object_get_data(G_OBJECT(btn), "member-box");
	on_zone_member_move(ctx, box, 1);
}

static void collect_members(ZoneEdit *ctx, struct cps_zone *z)
{
	collect_list(ctx->members, z->channels, &z->nchannels);
	z->nchannels_b = 0;
	if (ctx->members_b)
		collect_list(ctx->members_b, z->channels_b, &z->nchannels_b);
	if (ctx->selected_ab) {
		z->channel_a = selected_from_dropdown(ctx, ctx->sel_a);
		z->channel_b = selected_from_dropdown(ctx, ctx->sel_b);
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
	g_free(ctx->sel_nums);
	g_free(ctx);
}

static GtkWidget *make_member_column(ZoneEdit *ctx, const char *title, GtkListBox **out_box)
{
	GtkWidget *col, *scroll, *order, *up, *down;
	GtkListBox *box;

	col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(col, TRUE);
	gtk_widget_set_vexpand(col, TRUE);
	gtk_box_append(GTK_BOX(col), gtk_label_new(title));
	scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_widget_set_size_request(scroll, 200, 280);
	box = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(box), "boxed-list");
	gtk_list_box_set_selection_mode(box, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), GTK_WIDGET(box));
	gtk_box_append(GTK_BOX(col), scroll);
	order = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	up = gtk_button_new_with_label("Move up");
	down = gtk_button_new_with_label("Move down");
	g_object_set_data(G_OBJECT(up), "member-box", box);
	g_object_set_data(G_OBJECT(down), "member-box", box);
	g_signal_connect(up, "clicked", G_CALLBACK(on_zone_member_up_box), ctx);
	g_signal_connect(down, "clicked", G_CALLBACK(on_zone_member_down_box), ctx);
	gtk_box_append(GTK_BOX(order), up);
	gtk_box_append(GTK_BOX(order), down);
	gtk_box_append(GTK_BOX(col), order);
	*out_box = box;
	return col;
}

static void open_zone_dialog(AppState *st, const struct cps_zone *z, int is_new)
{
	ZoneEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	GtkWidget *lists, *avail_box, *mid, *add_btn, *rem_btn;
	GtkWidget *avail_scroll;
	struct cps_channel *chs;
	char title[48];
	int nch, cap = 4096;
	int row = 0;

	ctx->st = st;
	ctx->zone = *z;
	ctx->dual_ab = cps_gtk_is_tyt(st);
	ctx->selected_ab = cps_gtk_is_anytone(st);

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
	gtk_window_set_default_size(GTK_WINDOW(dialog), ctx->dual_ab ? 780 : 640, 520);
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

	if (ctx->selected_ab) {
		GtkWidget *la = gtk_label_new("Channel A");
		GtkWidget *lb = gtk_label_new("Channel B");
		gtk_widget_set_halign(la, GTK_ALIGN_END);
		gtk_widget_set_halign(lb, GTK_ALIGN_END);
		ctx->sel_a = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "(none)", NULL }));
		ctx->sel_b = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "(none)", NULL }));
		gtk_grid_attach(GTK_GRID(grid), la, 0, row, 1, 1);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->sel_a), 1, row, 1, 1);
		row++;
		gtk_grid_attach(GTK_GRID(grid), lb, 0, row, 1, 1);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->sel_b), 1, row, 1, 1);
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
	gtk_widget_set_size_request(avail_scroll, 200, 280);
	ctx->available = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(ctx->available), "boxed-list");
	gtk_list_box_set_selection_mode(ctx->available, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(avail_scroll),
				      GTK_WIDGET(ctx->available));
	gtk_box_append(GTK_BOX(avail_box), avail_scroll);
	gtk_box_append(GTK_BOX(lists), avail_box);

	mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_valign(mid, GTK_ALIGN_CENTER);
	if (ctx->dual_ab) {
		add_btn = gtk_button_new_with_label("Add → A");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), ctx);
		gtk_box_append(GTK_BOX(mid), add_btn);
		add_btn = gtk_button_new_with_label("Add → B");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add_b), ctx);
		gtk_box_append(GTK_BOX(mid), add_btn);
	} else {
		add_btn = gtk_button_new_with_label("Add →");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), ctx);
		gtk_box_append(GTK_BOX(mid), add_btn);
	}
	rem_btn = gtk_button_new_with_label("← Remove");
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_zone_remove), ctx);
	gtk_box_append(GTK_BOX(mid), rem_btn);
	gtk_box_append(GTK_BOX(lists), mid);

	gtk_box_append(GTK_BOX(lists),
		       make_member_column(ctx,
					  ctx->dual_ab ? "Channel A" : "In zone (order)",
					  &ctx->members));
	if (ctx->dual_ab)
		gtk_box_append(GTK_BOX(lists),
			       make_member_column(ctx, "Channel B", &ctx->members_b));

	for (int i = 0; i < z->nchannels && i < CPS_MAX_ZONE_CHANNELS; i++) {
		int num = z->channels[i];
		if (num >= 1)
			append_chan_row(ctx->members, num, chan_name(ctx, num));
	}
	if (ctx->members_b) {
		for (int i = 0; i < z->nchannels_b && i < CPS_MAX_ZONE_CHANNELS; i++) {
			int num = z->channels_b[i];
			if (num >= 1)
				append_chan_row(ctx->members_b, num, chan_name(ctx, num));
		}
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
			if (zones[i].nchannels_b > 0)
				snprintf(count, sizeof(count), "%d+%d",
					 zones[i].nchannels, zones[i].nchannels_b);
			else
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
