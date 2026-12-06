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
	GtkWidget *detail; /* form root (hidden when empty) */
	GtkWidget *empty; /* placeholder when nothing selected */
	GtkLabel *heading;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members; /* A bank / single membership list */
	GtkListBox *members_b; /* TYT B bank; NULL if unused */
	GtkDropDown *sel_a; /* AnyTone selected VFO A channel */
	GtkDropDown *sel_b;
	GtkWidget *apply;
	int *sel_nums; /* dropdown index → 1-based channel (0 = none) */
	int n_sel;
	int dual_ab; /* TYT A/B membership lists */
	int selected_ab; /* AnyTone home channel pickers */
	int loaded; /* detail has a zone */
	ZoneChanInfo *chans;
	int nchans;
} ZoneEdit;

static void rebuild_sel_dropdowns(ZoneEdit *ctx);
static void zone_detail_clear(ZoneEdit *ctx);
static void zone_detail_load(ZoneEdit *ctx, const struct cps_zone *z);
static void select_zone_number(GtkListBox *list, int number);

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
	int *nums;
	int n, cur_a = 0, cur_b = 0, sel_a = 0, sel_b = 0;
	char line[64];

	if (!ctx->selected_ab || !ctx->sel_a || !ctx->sel_b)
		return;

	/* Prefer the live dropdown choice; fall back to the loaded zone. */
	cur_a = selected_from_dropdown(ctx, ctx->sel_a);
	cur_b = selected_from_dropdown(ctx, ctx->sel_b);
	if (cur_a == 0)
		cur_a = ctx->zone.channel_a;
	if (cur_b == 0)
		cur_b = ctx->zone.channel_b;

	/*
	 * AnyTone VFO A/B home channels are any channel index, not only zone
	 * members. Listing only members was clearing valid A/B on every reload
	 * and writing 0xffff back on Apply.
	 */
	n = 1 + ctx->nchans;
	nums = g_new(int, (gsize)n);
	nums[0] = 0;
	for (int i = 0; i < ctx->nchans; i++)
		nums[1 + i] = ctx->chans[i].number;

	g_free(ctx->sel_nums);
	ctx->sel_nums = nums;
	ctx->n_sel = n;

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

	ctx->zone.channel_a = ctx->sel_nums[sel_a];
	ctx->zone.channel_b = ctx->sel_nums[sel_b];
}

static void on_zone_add_to(ZoneEdit *ctx, GtkListBox *dest)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->available);
	int num;

	if (!row || !dest || !ctx->loaded)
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

	if (!ctx->loaded)
		return;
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

	if (!box || !ctx->loaded)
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

static void on_zone_apply(GtkButton *btn, gpointer data)
{
	ZoneEdit *ctx = data;
	AppState *st;
	struct cps_zone z;
	int keep;
	(void)btn;

	if (!ctx->loaded || !ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->put_zone)
		return;

	st = ctx->st;
	z = ctx->zone;
	snprintf(z.name, sizeof(z.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &z);

	if (st->session->backend->put_zone(st->session, &z) != 0) {
		cps_gtk_toast(st, "Failed to save zone");
		return;
	}
	keep = z.number;
	cps_gtk_set_dirty(st, 1);
	cps_gtk_zones_reload(st);
	{
		GtkListBox *list = g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
		if (list)
			select_zone_number(list, keep);
	}
	cps_gtk_set_status(st, "Saved zone %03d", keep);
}

static void free_zone_edit(gpointer data)
{
	ZoneEdit *ctx = data;
	g_free(ctx->chans);
	g_free(ctx->sel_nums);
	g_free(ctx);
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
	/* Compact zone table (~Channels-style split, less width than channel grid). */
	gtk_paned_set_position(GTK_PANED(w), CLAMP(width * 2 / 5, 240, 380));
	g_object_set_data(G_OBJECT(w), "cps-pos-init", GINT_TO_POINTER(1));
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
	bind_list_scroll(scroll);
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

static void load_channel_catalog(ZoneEdit *ctx)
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
	ctx->chans = g_new0(ZoneChanInfo, (gsize)(nch > 0 ? nch : 1));
	for (int i = 0; i < nch; i++) {
		ctx->chans[i].number = chs[i].number;
		snprintf(ctx->chans[i].name, sizeof(ctx->chans[i].name), "%s", chs[i].name);
	}
	g_free(chs);
}

static ZoneEdit *build_zone_editor(AppState *st)
{
	ZoneEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *box, *grid, *lists, *avail_box, *xfer, *add_btn, *rem_btn;
	GtkWidget *avail_scroll;
	int row = 0;

	ctx->st = st;
	ctx->dual_ab = cps_gtk_is_tyt(st);
	ctx->selected_ab = cps_gtk_is_anytone(st);
	load_channel_catalog(ctx);

	/* No outer scrolled window: nested list scrollers must own height or
	 * preferred-size negotiation balloons the whole AdwViewStack. */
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
	if (ctx->dual_ab) {
		add_btn = gtk_button_new_with_label("Add → A");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), ctx);
		gtk_box_append(GTK_BOX(xfer), add_btn);
		add_btn = gtk_button_new_with_label("Add → B");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add_b), ctx);
		gtk_box_append(GTK_BOX(xfer), add_btn);
	} else {
		add_btn = gtk_button_new_with_label("Add →");
		g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), ctx);
		gtk_box_append(GTK_BOX(xfer), add_btn);
	}
	rem_btn = gtk_button_new_with_label("← Remove");
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_zone_remove), ctx);
	gtk_box_append(GTK_BOX(xfer), rem_btn);
	gtk_box_append(GTK_BOX(avail_box), xfer);
	gtk_box_append(GTK_BOX(lists), avail_box);

	gtk_box_append(GTK_BOX(lists),
		       make_member_column(ctx,
					  ctx->dual_ab ? "Channel A" : "In zone (order)",
					  &ctx->members));
	if (ctx->dual_ab)
		gtk_box_append(GTK_BOX(lists),
			       make_member_column(ctx, "Channel B", &ctx->members_b));

	ctx->apply = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ctx->apply, "suggested-action");
	gtk_widget_set_halign(ctx->apply, GTK_ALIGN_START);
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_zone_apply), ctx);
	gtk_box_append(GTK_BOX(box), ctx->apply);

	ctx->empty = gtk_label_new("Select a zone to edit.");
	gtk_widget_set_hexpand(ctx->empty, TRUE);
	gtk_widget_set_vexpand(ctx->empty, TRUE);
	gtk_label_set_justify(GTK_LABEL(ctx->empty), GTK_JUSTIFY_CENTER);
	gtk_widget_set_halign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(ctx->empty, GTK_ALIGN_CENTER);

	zone_detail_clear(ctx);
	return ctx;
}

static void zone_detail_clear(ZoneEdit *ctx)
{
	char title[48];

	ctx->loaded = 0;
	memset(&ctx->zone, 0, sizeof(ctx->zone));
	snprintf(title, sizeof(title), "Zone");
	gtk_label_set_text(ctx->heading, title);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), "");
	clear_list_box(ctx->members);
	if (ctx->members_b)
		clear_list_box(ctx->members_b);
	clear_list_box(ctx->available);
	gtk_widget_set_sensitive(ctx->detail, FALSE);
	gtk_widget_set_visible(ctx->empty, TRUE);
	gtk_widget_set_visible(ctx->detail, FALSE);
}

static void zone_detail_load(ZoneEdit *ctx, const struct cps_zone *z)
{
	char title[64];

	ctx->zone = *z;
	ctx->loaded = 1;
	snprintf(title, sizeof(title), "Zone %03d", z->number);
	gtk_label_set_text(ctx->heading, title);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), z->name);

	clear_list_box(ctx->members);
	if (ctx->members_b)
		clear_list_box(ctx->members_b);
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

	gtk_widget_set_sensitive(ctx->detail, TRUE);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail, TRUE);
}

static void on_zone_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	ZoneEdit *ctx = data;
	struct cps_zone *z;
	(void)box;

	if (!row) {
		zone_detail_clear(ctx);
		return;
	}
	z = g_object_get_data(G_OBJECT(row), "zone");
	if (z)
		zone_detail_load(ctx, z);
	else
		zone_detail_clear(ctx);
}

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

static GdkContentProvider *on_zone_drag_prepare(GtkDragSource *source, double x, double y,
						 gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_zone *z = g_object_get_data(G_OBJECT(widget), "zone");
	(void)x;
	(void)y;
	(void)data;

	if (!z)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, z->number);
}

static gboolean on_zone_drop(GtkDropTarget *target, const GValue *value, double x, double y,
			     gpointer data)
{
	AppState *st = data;
	GtkWidget *list_w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
	GtkListBox *list = GTK_LIST_BOX(list_w);
	GtkListBoxRow *dest;
	struct cps_zone *dz;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dz = g_object_get_data(G_OBJECT(dest), "zone");
	if (!dz)
		return FALSE;
	dest_num = dz->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_zone_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder zone");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_zones_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
		if (reloaded)
			select_zone_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved zone %03d ↔ %03d", src_num, dest_num);
	return TRUE;
}

static void zone_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_zone_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void zone_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_zone_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

static void on_delete_zone(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	GtkListBox *list;
	GtkListBoxRow *row;
	struct cps_zone *cur;
	struct cps_zone z;
	int num;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->put_zone)
		return;
	list = g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
	if (!list)
		return;
	row = selected_zone_row(list);
	if (!row)
		return;
	cur = g_object_get_data(G_OBJECT(row), "zone");
	if (!cur)
		return;
	num = cur->number;
	memset(&z, 0, sizeof(z));
	z.number = num;
	/* Empty name + no members clears the slot for backends that keep fixed banks. */
	if (st->session->backend->put_zone(st->session, &z) != 0) {
		cps_gtk_toast(st, "Failed to delete zone");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_zones_reload(st);
	cps_gtk_set_status(st, "Deleted zone %03d", num);
	cps_gtk_toast(st, "Zone deleted");
}

static void on_add_zone(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	ZoneEdit *ctx;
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

	ctx = g_object_get_data(G_OBJECT(st->zones_host), "zone-edit");
	if (ctx) {
		GtkListBox *lbox = g_object_get_data(G_OBJECT(st->zones_host), "zone-list");
		if (lbox)
			gtk_list_box_unselect_all(lbox);
		zone_detail_load(ctx, &z);
	}
}

void cps_gtk_zones_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add, *paned, *right;
	ZoneEdit *ctx;
	struct cps_zone *zones;
	int n, cap = 256, keep = 0;

	ctx = g_object_get_data(G_OBJECT(st->zones_host), "zone-edit");
	if (ctx && ctx->loaded)
		keep = ctx->zone.number;

	while ((child = gtk_widget_get_first_child(st->zones_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->zones_host), child);
	g_object_set_data(G_OBJECT(st->zones_host), "zone-edit", NULL);
	g_object_set_data(G_OBJECT(st->zones_host), "zone-list", NULL);

	if (!st->session || !st->session->backend || !st->session->backend->list_zones) {
		gtk_box_append(GTK_BOX(st->zones_host),
			       gtk_label_new("Zones require a codeplug with zone support."));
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
		GtkWidget *del;
		add = gtk_button_new_with_label("Add zone");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_zone), st);
		gtk_box_append(GTK_BOX(toolbar), add);
		del = gtk_button_new_with_label("Delete");
		gtk_widget_add_css_class(del, "destructive-action");
		g_signal_connect(del, "clicked", G_CALLBACK(on_delete_zone), st);
		gtk_box_append(GTK_BOX(toolbar), del);
	}
	{
		GtkWidget *up = gtk_button_new_with_label("Move up");
		GtkWidget *down = gtk_button_new_with_label("Move down");
		GtkWidget *hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_zone_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_zone_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d zone%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->zones_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	/* Same master/detail paned behavior as Channels; start ~1/3 for the
	 * compact zone table so Available/Members still fit on the right. */
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_resize_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_master_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->zones_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 280, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->zones_host), "zone-list", list);
	if (st->session->backend->put_zone && st->session->backend->get_zone)
		zone_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_zone_editor(st);
	g_object_set_data_full(G_OBJECT(st->zones_host), "zone-edit", ctx, free_zone_edit);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	if (st->session->backend->put_zone)
		g_signal_connect(list, "row-selected", G_CALLBACK(on_zone_selected), ctx);

	{
		static const CpsGtkCol cols[] = {
			{ "#", 4, 0.0f, 0 },
			{ "Name", 14, 0.0f, 1 },
			{ "Channels", 8, 1.0f, 0 },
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
			if (st->session->backend->put_zone && st->session->backend->get_zone)
				zone_row_enable_drag(row);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(zones);

	if (n == 0) {
		GtkWidget *hint = gtk_label_new("No zones programmed — click Add zone.");
		gtk_widget_set_margin_bottom(hint, 8);
		gtk_box_append(GTK_BOX(toolbar), hint);
	}

	if (keep > 0)
		select_zone_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *child;
		for (child = gtk_widget_get_first_child(list); child;
		     child = gtk_widget_get_next_sibling(child)) {
			if (GTK_IS_LIST_BOX_ROW(child) &&
			    g_object_get_data(G_OBJECT(child), "zone")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list),
							GTK_LIST_BOX_ROW(child));
				break;
			}
		}
	}
}

void cps_gtk_zones_build(AppState *st)
{
	st->zones_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->zones_host, TRUE);
	gtk_widget_set_vexpand(st->zones_host, TRUE);
	cps_gtk_zones_reload(st);
}
