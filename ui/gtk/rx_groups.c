#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	int number;
	char name[32];
} RxgContactInfo;

typedef struct {
	AppState *st;
	struct cps_rx_group group;
	GtkWidget *detail;
	GtkWidget *empty;
	GtkLabel *heading;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members;
	GtkWidget *apply;
	int loaded;
	RxgContactInfo *contacts;
	int ncontacts;
} RxgEdit;

static void rxg_detail_clear(RxgEdit *ctx);
static void rxg_detail_load(RxgEdit *ctx, const struct cps_rx_group *g);
static void select_rxg_number(GtkListBox *list, int number);

static void clear_list_box(GtkListBox *box)
{
	GtkWidget *child;

	if (!box)
		return;
	while ((child = gtk_widget_get_first_child(GTK_WIDGET(box))) != NULL)
		gtk_list_box_remove(box, child);
}

static void append_contact_row(GtkListBox *box, int number, const char *name)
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
	g_object_set_data(G_OBJECT(row), "ct-number", GINT_TO_POINTER(number));
	gtk_list_box_append(box, row);
}

static int row_ct_number(GtkListBoxRow *row)
{
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "ct-number"));
}

static int member_contains(RxgEdit *ctx, int number)
{
	GtkWidget *child;

	if (!ctx->members)
		return 0;
	child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
	while (child) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_ct_number(GTK_LIST_BOX_ROW(child)) == number)
			return 1;
		child = gtk_widget_get_next_sibling(child);
	}
	return 0;
}

static const char *contact_name(RxgEdit *ctx, int number)
{
	for (int i = 0; i < ctx->ncontacts; i++) {
		if (ctx->contacts[i].number == number)
			return ctx->contacts[i].name;
	}
	return "";
}

static void rebuild_available(RxgEdit *ctx)
{
	clear_list_box(ctx->available);
	for (int i = 0; i < ctx->ncontacts; i++) {
		if (!member_contains(ctx, ctx->contacts[i].number))
			append_contact_row(ctx->available, ctx->contacts[i].number,
					   ctx->contacts[i].name);
	}
}

static void on_rxg_add(GtkButton *btn, gpointer data)
{
	RxgEdit *ctx = data;
	GtkListBoxRow *row;
	int num;
	(void)btn;

	if (!ctx->loaded)
		return;
	row = gtk_list_box_get_selected_row(ctx->available);
	if (!row)
		return;
	num = row_ct_number(row);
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
		if (count >= CPS_MAX_RXG_MEMBERS) {
			cps_gtk_toast(ctx->st, "RX group is full (64 members)");
			return;
		}
	}
	append_contact_row(ctx->members, num, contact_name(ctx, num));
	rebuild_available(ctx);
}

static void on_rxg_remove(GtkButton *btn, gpointer data)
{
	RxgEdit *ctx = data;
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

static void collect_members(RxgEdit *ctx, struct cps_rx_group *g)
{
	GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));

	g->nmembers = 0;
	while (child && g->nmembers < CPS_MAX_RXG_MEMBERS) {
		if (GTK_IS_LIST_BOX_ROW(child)) {
			int n = row_ct_number(GTK_LIST_BOX_ROW(child));
			if (n >= 1)
				g->members[g->nmembers++] = n;
		}
		child = gtk_widget_get_next_sibling(child);
	}
}

static void on_rxg_apply(GtkButton *btn, gpointer data)
{
	RxgEdit *ctx = data;
	struct cps_rx_group g;
	int keep;
	(void)btn;

	if (!ctx->loaded || !ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->put_rx_group)
		return;

	g = ctx->group;
	snprintf(g.name, sizeof(g.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &g);

	if (ctx->st->session->backend->put_rx_group(ctx->st->session, &g) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save RX group");
		return;
	}
	keep = g.number;
	cps_gtk_set_dirty(ctx->st, 1);
	cps_gtk_toast(ctx->st, "RX group saved");
	cps_gtk_rx_groups_reload(ctx->st);
	{
		GtkListBox *list =
			g_object_get_data(G_OBJECT(ctx->st->rx_groups_host), "rxg-list");
		if (list)
			select_rxg_number(list, keep);
	}
}

static void free_rxg_edit(gpointer data)
{
	RxgEdit *ctx = data;

	g_free(ctx->contacts);
	g_free(ctx);
}

static void load_contact_catalog(RxgEdit *ctx)
{
	struct cps_contact *cts;
	int nct, cap = 1024;

	g_free(ctx->contacts);
	ctx->contacts = NULL;
	ctx->ncontacts = 0;
	if (!ctx->st->session || !ctx->st->session->backend ||
	    !ctx->st->session->backend->list_contacts)
		return;

	cts = g_new0(struct cps_contact, (gsize)cap);
	nct = ctx->st->session->backend->list_contacts(ctx->st->session, cts, (size_t)cap);
	if (nct < 0)
		nct = 0;
	ctx->ncontacts = nct;
	ctx->contacts = g_new0(RxgContactInfo, (gsize)(nct > 0 ? nct : 1));
	for (int i = 0; i < nct; i++) {
		ctx->contacts[i].number = cts[i].number;
		snprintf(ctx->contacts[i].name, sizeof(ctx->contacts[i].name), "%s",
			 cts[i].name);
	}
	g_free(cts);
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

static RxgEdit *build_rxg_editor(AppState *st)
{
	RxgEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *box, *grid, *lists, *avail_box, *mem_box, *xfer;
	GtkWidget *add_btn, *rem_btn, *avail_scroll, *mem_scroll;
	int row = 0;

	ctx->st = st;
	load_contact_catalog(ctx);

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
	gtk_box_append(GTK_BOX(avail_box), gtk_label_new("Available contacts"));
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
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_rxg_add), ctx);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_rxg_remove), ctx);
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
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_rxg_apply), ctx);
	gtk_box_append(GTK_BOX(box), ctx->apply);

	ctx->empty = gtk_label_new("Select an RX group to edit, or add a new one.");
	gtk_widget_set_hexpand(ctx->empty, TRUE);
	gtk_widget_set_vexpand(ctx->empty, TRUE);
	gtk_label_set_justify(GTK_LABEL(ctx->empty), GTK_JUSTIFY_CENTER);
	gtk_widget_set_halign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(ctx->empty, GTK_ALIGN_CENTER);

	rxg_detail_clear(ctx);
	return ctx;
}

static void rxg_detail_clear(RxgEdit *ctx)
{
	if (!ctx)
		return;
	ctx->loaded = 0;
	memset(&ctx->group, 0, sizeof(ctx->group));
	gtk_label_set_text(ctx->heading, "RX group");
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), "");
	clear_list_box(ctx->members);
	clear_list_box(ctx->available);
	gtk_widget_set_sensitive(ctx->detail, FALSE);
	gtk_widget_set_visible(ctx->empty, TRUE);
	gtk_widget_set_visible(ctx->detail, FALSE);
}

static void rxg_detail_load(RxgEdit *ctx, const struct cps_rx_group *g)
{
	char title[64];

	if (!ctx || !g)
		return;
	ctx->group = *g;
	ctx->loaded = 1;
	snprintf(title, sizeof(title), "RX group %03d", g->number);
	gtk_label_set_text(ctx->heading, title);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), g->name);

	clear_list_box(ctx->members);
	for (int i = 0; i < g->nmembers && i < CPS_MAX_RXG_MEMBERS; i++) {
		int num = g->members[i];
		if (num >= 1)
			append_contact_row(ctx->members, num, contact_name(ctx, num));
	}
	rebuild_available(ctx);

	gtk_widget_set_sensitive(ctx->detail, TRUE);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail, TRUE);
}

static void on_rxg_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	RxgEdit *ctx = data;
	struct cps_rx_group *g;
	(void)box;

	if (!ctx)
		return;
	if (!row) {
		rxg_detail_clear(ctx);
		return;
	}
	g = g_object_get_data(G_OBJECT(row), "rx-group");
	if (g)
		rxg_detail_load(ctx, g);
	else
		rxg_detail_clear(ctx);
}

static void select_rxg_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	if (!list || number < 1)
		return;
	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_rx_group *g;

		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		g = g_object_get_data(G_OBJECT(child), "rx-group");
		if (g && g->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			gtk_widget_grab_focus(child);
			return;
		}
	}
}

static int find_rxg(const struct cps_rx_group *list, int n, int number,
		    struct cps_rx_group *out)
{
	for (int i = 0; i < n; i++) {
		if (list[i].number == number) {
			*out = list[i];
			return 0;
		}
	}
	return -1;
}

static int swap_rxg_slots(AppState *st, int na, int nb)
{
	struct cps_rx_group *list;
	struct cps_rx_group a, b;
	int n, cap = 256;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->list_rx_groups || !be->put_rx_group)
		return -1;
	list = g_new0(struct cps_rx_group, (gsize)cap);
	n = be->list_rx_groups(st->session, list, (size_t)cap);
	if (n < 0) {
		g_free(list);
		return -1;
	}
	if (find_rxg(list, n, na, &a) != 0 || find_rxg(list, n, nb, &b) != 0) {
		g_free(list);
		return -1;
	}
	g_free(list);
	a.number = nb;
	b.number = na;
	if (be->put_rx_group(st->session, &a) != 0)
		return -1;
	if (be->put_rx_group(st->session, &b) != 0)
		return -1;
	return 0;
}

static GtkListBoxRow *selected_rxg_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "rx-group"))
		return NULL;
	return row;
}

static void on_move_rxg(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_rx_group *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-list");
	if (!list)
		return;
	row = selected_rxg_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "rx-group");
	b = g_object_get_data(G_OBJECT(other), "rx-group");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_rxg_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move RX group");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_rx_groups_reload(st);
	list = g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-list");
	if (list)
		select_rxg_number(list, nb);
	cps_gtk_set_status(st, "Moved RX group %03d ↔ %03d", na, nb);
}

static void on_rxg_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_rxg(data, -1);
}

static void on_rxg_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_rxg(data, 1);
}

static GdkContentProvider *on_rxg_drag_prepare(GtkDragSource *source, double x, double y,
						gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_rx_group *g = g_object_get_data(G_OBJECT(widget), "rx-group");
	(void)x;
	(void)y;
	(void)data;

	if (!g)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, g->number);
}

static gboolean on_rxg_drop(GtkDropTarget *target, const GValue *value, double x, double y,
			    gpointer data)
{
	AppState *st = data;
	GtkListBox *list =
		GTK_LIST_BOX(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target)));
	GtkListBoxRow *dest;
	struct cps_rx_group *dg;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dg = g_object_get_data(G_OBJECT(dest), "rx-group");
	if (!dg)
		return FALSE;
	dest_num = dg->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_rxg_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder RX group");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_rx_groups_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-list");
		if (reloaded)
			select_rxg_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved RX group %03d ↔ %03d", src_num, dest_num);
	return TRUE;
}

static void rxg_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_rxg_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void rxg_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_rxg_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

static void on_add_rxg(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	RxgEdit *ctx;
	struct cps_rx_group *list;
	struct cps_rx_group g;
	int n, num = 1;
	int slot_used[251];
	const int max_groups = 250;
	(void)btn;

	if (!st->session || !st->session->backend->list_rx_groups ||
	    !st->session->backend->put_rx_group)
		return;

	list = g_new0(struct cps_rx_group, (gsize)max_groups);
	n = st->session->backend->list_rx_groups(st->session, list, (size_t)max_groups);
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
		cps_gtk_toast(st, "No free RX group slots");
		return;
	}
	memset(&g, 0, sizeof(g));
	g.number = num;
	snprintf(g.name, sizeof(g.name), "RX Group %d", num);

	ctx = g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-edit");
	if (!ctx)
		return;
	{
		GtkListBox *lbox =
			g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-list");
		if (lbox)
			gtk_list_box_unselect_all(lbox);
	}
	rxg_detail_load(ctx, &g);
	cps_gtk_toast(st, "New RX group pending — edit fields and click Apply");
}

void cps_gtk_rx_groups_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add, *paned, *right;
	RxgEdit *ctx;
	struct cps_rx_group *groups;
	int n, cap = 256, keep = 0;

	ctx = g_object_get_data(G_OBJECT(st->rx_groups_host), "rxg-edit");
	if (ctx && ctx->loaded)
		keep = ctx->group.number;

	while ((child = gtk_widget_get_first_child(st->rx_groups_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->rx_groups_host), child);
	g_object_set_data(G_OBJECT(st->rx_groups_host), "rxg-edit", NULL);
	g_object_set_data(G_OBJECT(st->rx_groups_host), "rxg-list", NULL);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_rx_groups) {
		gtk_box_append(GTK_BOX(st->rx_groups_host),
			       gtk_label_new("RX groups require a codeplug with RX-group support."));
		return;
	}

	groups = g_new0(struct cps_rx_group, (gsize)cap);
	n = st->session->backend->list_rx_groups(st->session, groups, (size_t)cap);
	if (n < 0) {
		g_free(groups);
		gtk_box_append(GTK_BOX(st->rx_groups_host),
			       gtk_label_new("Could not load RX groups."));
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	if (st->session->backend->put_rx_group) {
		GtkWidget *up, *down, *hint;
		add = gtk_button_new_with_label("Add RX group");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_rxg), st);
		gtk_box_append(GTK_BOX(toolbar), add);
		up = gtk_button_new_with_label("Move up");
		down = gtk_button_new_with_label("Move down");
		hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_rxg_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_rxg_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d RX group%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(toolbar),
			       gtk_label_new("No RX groups — click Add RX group."));
	gtk_box_append(GTK_BOX(st->rx_groups_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_resize_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_master_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->rx_groups_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 280, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->rx_groups_host), "rxg-list", list);
	if (st->session->backend->put_rx_group)
		rxg_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_rxg_editor(st);
	g_object_set_data_full(G_OBJECT(st->rx_groups_host), "rxg-edit", ctx, free_rxg_edit);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	if (st->session->backend->put_rx_group)
		g_signal_connect(list, "row-selected", G_CALLBACK(on_rxg_selected), ctx);

	{
		static const CpsGtkCol cols[] = {
			{ "#", 4, 0.0f, 0 },
			{ "Name", 16, 0.0f, 1 },
			{ "Members", 10, 1.0f, 0 },
		};
		const int ncols = (int)G_N_ELEMENTS(cols);
		cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

		for (int i = 0; i < n; i++) {
			struct cps_rx_group *copy = g_memdup2(&groups[i], sizeof(groups[i]));
			char num[8], count[16];
			const char *cells[3];
			GtkWidget *row;

			snprintf(num, sizeof(num), "%03d", groups[i].number);
			snprintf(count, sizeof(count), "%d", groups[i].nmembers);
			cells[0] = num;
			cells[1] = groups[i].name[0] ? groups[i].name : "(unnamed)";
			cells[2] = count;

			row = gtk_list_box_row_new();
			gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
						  cps_gtk_table_row(cols, cells, ncols, 0));
			g_object_set_data_full(G_OBJECT(row), "rx-group", copy, g_free);
			if (st->session->backend->put_rx_group)
				rxg_row_enable_drag(row);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(groups);

	if (keep > 0)
		select_rxg_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *c;
		for (c = gtk_widget_get_first_child(list); c;
		     c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_LIST_BOX_ROW(c) &&
			    g_object_get_data(G_OBJECT(c), "rx-group")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list),
							GTK_LIST_BOX_ROW(c));
				break;
			}
		}
	}
}

void cps_gtk_rx_groups_build(AppState *st)
{
	st->rx_groups_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->rx_groups_host, TRUE);
	gtk_widget_set_vexpand(st->rx_groups_host, TRUE);
	cps_gtk_rx_groups_reload(st);
}
