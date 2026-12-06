#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	AppState *st;
	struct cps_radio_id rid;
	GtkWidget *detail;
	GtkWidget *empty;
	GtkLabel *heading;
	GtkEntry *name;
	GtkEntry *id;
	GtkWidget *apply;
	int loaded;
} RadioIdEdit;

static void rid_detail_clear(RadioIdEdit *ctx);
static void rid_detail_load(RadioIdEdit *ctx, const struct cps_radio_id *r);
static void select_radio_id_number(GtkListBox *list, int number);

static void free_radio_id_edit(gpointer data)
{
	g_free(data);
}

static void rid_detail_clear(RadioIdEdit *ctx)
{
	if (!ctx)
		return;
	ctx->loaded = 0;
	memset(&ctx->rid, 0, sizeof(ctx->rid));
	if (ctx->empty)
		gtk_widget_set_visible(ctx->empty, TRUE);
	if (ctx->detail)
		gtk_widget_set_visible(ctx->detail, FALSE);
}

static void rid_detail_load(RadioIdEdit *ctx, const struct cps_radio_id *r)
{
	char heading[64], idbuf[32];

	if (!ctx || !r)
		return;
	ctx->rid = *r;
	ctx->loaded = 1;
	snprintf(heading, sizeof(heading), "Radio ID %d", r->number);
	gtk_label_set_text(ctx->heading, heading);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), r->name);
	snprintf(idbuf, sizeof(idbuf), "%u", r->id);
	gtk_editable_set_text(GTK_EDITABLE(ctx->id), idbuf);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail, TRUE);
}

static void select_radio_id_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	if (!list || number < 1)
		return;
	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_radio_id *r;

		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		r = g_object_get_data(G_OBJECT(child), "radio-id");
		if (r && r->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			return;
		}
	}
}

static void on_radio_id_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	RadioIdEdit *ctx = data;
	struct cps_radio_id *r;
	(void)box;

	if (!ctx)
		return;
	if (!row) {
		rid_detail_clear(ctx);
		return;
	}
	r = g_object_get_data(G_OBJECT(row), "radio-id");
	if (r)
		rid_detail_load(ctx, r);
	else
		rid_detail_clear(ctx);
}

static void on_radio_id_apply(GtkButton *btn, gpointer data)
{
	RadioIdEdit *ctx = data;
	struct cps_radio_id r;
	unsigned long id = 0;
	(void)btn;

	if (!ctx || !ctx->loaded || !ctx->st->session ||
	    !ctx->st->session->backend->put_radio_id)
		return;
	r = ctx->rid;
	snprintf(r.name, sizeof(r.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->id)), "%lu", &id);
	r.id = (uint32_t)id;

	if (ctx->st->session->backend->put_radio_id(ctx->st->session, &r) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save radio ID");
		return;
	}
	{
		AppState *st = ctx->st;
		int keep = r.number;

		cps_gtk_set_dirty(st, 1);
		cps_gtk_toast(st, "Radio ID saved");
		/* reload frees this RadioIdEdit — do not touch ctx afterward */
		cps_gtk_radio_ids_reload(st);
		{
			GtkListBox *list =
				g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-list");
			if (list)
				select_radio_id_number(list, keep);
		}
	}
}

static RadioIdEdit *build_radio_id_editor(AppState *st)
{
	RadioIdEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *scroll, *box, *grid, *actions;
	int row = 0;

	ctx->st = st;
	ctx->empty = gtk_label_new("Select a radio ID to edit, or add a new one.");
	gtk_widget_set_halign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(ctx->empty, GTK_ALIGN_CENTER);
	gtk_widget_set_hexpand(ctx->empty, TRUE);
	gtk_widget_set_vexpand(ctx->empty, TRUE);

	scroll = gtk_scrolled_window_new();
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(box, 16);
	gtk_widget_set_margin_bottom(box, 16);
	gtk_widget_set_margin_start(box, 16);
	gtk_widget_set_margin_end(box, 16);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), box);
	ctx->detail = scroll;
	gtk_widget_set_visible(ctx->detail, FALSE);

	ctx->heading = GTK_LABEL(gtk_label_new(""));
	gtk_widget_add_css_class(GTK_WIDGET(ctx->heading), "title-2");
	gtk_widget_set_halign(GTK_WIDGET(ctx->heading), GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(box), GTK_WIDGET(ctx->heading));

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

	ctx->name = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_max_length(ctx->name, 16);
	gtk_widget_set_hexpand(GTK_WIDGET(ctx->name), TRUE);
	ROW("Name", GTK_WIDGET(ctx->name));
	ctx->id = GTK_ENTRY(gtk_entry_new());
	gtk_widget_set_hexpand(GTK_WIDGET(ctx->id), TRUE);
	ROW("DMR ID", GTK_WIDGET(ctx->id));
#undef ROW

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	ctx->apply = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ctx->apply, "suggested-action");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_radio_id_apply), ctx);
	gtk_box_append(GTK_BOX(actions), ctx->apply);
	gtk_box_append(GTK_BOX(box), actions);
	return ctx;
}

static int find_radio_id(const struct cps_radio_id *list, int n, int number,
			 struct cps_radio_id *out)
{
	for (int i = 0; i < n; i++) {
		if (list[i].number == number) {
			*out = list[i];
			return 0;
		}
	}
	return -1;
}

static int swap_radio_id_slots(AppState *st, int na, int nb)
{
	struct cps_radio_id *list;
	struct cps_radio_id a, b;
	int n, cap = 256;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->list_radio_ids || !be->put_radio_id)
		return -1;
	list = g_new0(struct cps_radio_id, (gsize)cap);
	n = be->list_radio_ids(st->session, list, (size_t)cap);
	if (n < 0) {
		g_free(list);
		return -1;
	}
	if (find_radio_id(list, n, na, &a) != 0 || find_radio_id(list, n, nb, &b) != 0) {
		g_free(list);
		return -1;
	}
	g_free(list);
	a.number = nb;
	b.number = na;
	if (be->put_radio_id(st->session, &a) != 0)
		return -1;
	if (be->put_radio_id(st->session, &b) != 0)
		return -1;
	return 0;
}

static GtkListBoxRow *selected_radio_id_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "radio-id"))
		return NULL;
	return row;
}

static void on_move_radio_id(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_radio_id *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-list");
	if (!list)
		return;
	row = selected_radio_id_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "radio-id");
	b = g_object_get_data(G_OBJECT(other), "radio-id");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_radio_id_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move radio ID");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_radio_ids_reload(st);
	list = g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-list");
	if (list)
		select_radio_id_number(list, nb);
	cps_gtk_set_status(st, "Moved radio ID %03d ↔ %03d", na, nb);
}

static void on_radio_id_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_radio_id(data, -1);
}

static void on_radio_id_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_radio_id(data, 1);
}

static GdkContentProvider *on_radio_id_drag_prepare(GtkDragSource *source, double x, double y,
						    gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_radio_id *r = g_object_get_data(G_OBJECT(widget), "radio-id");
	(void)x;
	(void)y;
	(void)data;

	if (!r)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, r->number);
}

static gboolean on_radio_id_drop(GtkDropTarget *target, const GValue *value, double x, double y,
				 gpointer data)
{
	AppState *st = data;
	GtkListBox *list =
		GTK_LIST_BOX(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target)));
	GtkListBoxRow *dest;
	struct cps_radio_id *dr;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dr = g_object_get_data(G_OBJECT(dest), "radio-id");
	if (!dr)
		return FALSE;
	dest_num = dr->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_radio_id_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder radio ID");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_radio_ids_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-list");
		if (reloaded)
			select_radio_id_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved radio ID %03d ↔ %03d", src_num, dest_num);
	return TRUE;
}

static void radio_id_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_radio_id_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void radio_id_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_radio_id_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

static void on_add_radio_id(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	RadioIdEdit *ctx;
	struct cps_radio_id list[256];
	struct cps_radio_id r;
	int n, slot_used[251];
	int num = 1;
	(void)btn;

	if (!st->session || !st->session->backend->list_radio_ids ||
	    !st->session->backend->put_radio_id)
		return;
	memset(slot_used, 0, sizeof(slot_used));
	n = st->session->backend->list_radio_ids(st->session, list, 256);
	if (n < 0)
		n = 0;
	for (int i = 0; i < n; i++) {
		if (list[i].number >= 1 && list[i].number <= 250)
			slot_used[list[i].number] = 1;
	}
	while (num <= 250 && slot_used[num])
		num++;
	if (num > 250) {
		cps_gtk_toast(st, "No free radio ID slots");
		return;
	}
	memset(&r, 0, sizeof(r));
	r.number = num;
	snprintf(r.name, sizeof(r.name), "ID %d", num);

	ctx = g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-edit");
	if (!ctx)
		return;
	{
		GtkListBox *list =
			g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-list");
		if (list)
			gtk_list_box_unselect_all(list);
	}
	rid_detail_load(ctx, &r);
	cps_gtk_toast(st, "New radio ID pending — edit fields and click Apply");
}

static void on_radio_ids_paned_map(GtkWidget *w, gpointer data)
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

void cps_gtk_radio_ids_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add, *paned, *right;
	RadioIdEdit *ctx;
	struct cps_radio_id *ids;
	int n, cap = 256, keep = 0;

	ctx = g_object_get_data(G_OBJECT(st->radio_ids_host), "radio-id-edit");
	if (ctx && ctx->loaded)
		keep = ctx->rid.number;

	while ((child = gtk_widget_get_first_child(st->radio_ids_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->radio_ids_host), child);
	g_object_set_data(G_OBJECT(st->radio_ids_host), "radio-id-edit", NULL);
	g_object_set_data(G_OBJECT(st->radio_ids_host), "radio-id-list", NULL);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_radio_ids) {
		gtk_box_append(GTK_BOX(st->radio_ids_host),
			       gtk_label_new("Radio IDs require a codeplug with radio-ID support."));
		return;
	}

	ids = g_new0(struct cps_radio_id, (gsize)cap);
	n = st->session->backend->list_radio_ids(st->session, ids, (size_t)cap);
	if (n < 0) {
		/* Keep the editor usable; treat as empty until a successful Read. */
		n = 0;
		cps_gtk_set_status(st, "Radio IDs unavailable — try Read from radio");
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	if (st->session->backend->put_radio_id) {
		GtkWidget *up, *down, *hint;
		add = gtk_button_new_with_label("Add radio ID");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_radio_id), st);
		gtk_box_append(GTK_BOX(toolbar), add);
		up = gtk_button_new_with_label("Move up");
		down = gtk_button_new_with_label("Move down");
		hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_radio_id_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_radio_id_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d radio ID%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(toolbar),
			       gtk_label_new("No radio IDs — click Add radio ID."));
	gtk_box_append(GTK_BOX(st->radio_ids_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_resize_end_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_radio_ids_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->radio_ids_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 240, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->radio_ids_host), "radio-id-list", list);
	if (st->session->backend->put_radio_id)
		radio_id_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_radio_id_editor(st);
	g_object_set_data_full(G_OBJECT(st->radio_ids_host), "radio-id-edit", ctx,
			       free_radio_id_edit);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_widget_set_size_request(right, 280, -1);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	if (st->session->backend->put_radio_id)
		g_signal_connect(list, "row-selected", G_CALLBACK(on_radio_id_selected),
				 ctx);

	{
		static const CpsGtkCol cols[] = {
			{ "#", 4, 0.0f, 0 },
			{ "Name", 16, 0.0f, 1 },
			{ "DMR ID", 12, 1.0f, 0 },
		};
		const int ncols = (int)G_N_ELEMENTS(cols);
		cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

		for (int i = 0; i < n; i++) {
			struct cps_radio_id *copy = g_memdup2(&ids[i], sizeof(ids[i]));
			char num[8], idbuf[16];
			const char *cells[3];
			GtkWidget *row;

			snprintf(num, sizeof(num), "%03d", ids[i].number);
			snprintf(idbuf, sizeof(idbuf), "%u", ids[i].id);
			cells[0] = num;
			cells[1] = ids[i].name[0] ? ids[i].name : "(unnamed)";
			cells[2] = idbuf;

			row = gtk_list_box_row_new();
			gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
						  cps_gtk_table_row(cols, cells, ncols, 0));
			g_object_set_data_full(G_OBJECT(row), "radio-id", copy, g_free);
			if (st->session->backend->put_radio_id)
				radio_id_row_enable_drag(row);
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(ids);

	if (keep > 0)
		select_radio_id_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *c;
		for (c = gtk_widget_get_first_child(list); c;
		     c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_LIST_BOX_ROW(c) &&
			    g_object_get_data(G_OBJECT(c), "radio-id")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list),
							GTK_LIST_BOX_ROW(c));
				break;
			}
		}
	}
}

void cps_gtk_radio_ids_build(AppState *st)
{
	st->radio_ids_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->radio_ids_host, TRUE);
	gtk_widget_set_vexpand(st->radio_ids_host, TRUE);
	cps_gtk_radio_ids_reload(st);
}
