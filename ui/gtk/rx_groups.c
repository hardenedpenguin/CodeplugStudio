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
	GtkWindow *dialog;
	GtkEntry *name;
	GtkListBox *available;
	GtkListBox *members;
	RxgContactInfo *contacts;
	int ncontacts;
} RxgEdit;

static void clear_list_box(GtkListBox *box)
{
	GtkWidget *child;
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
	GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(ctx->members));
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
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->available);
	int num;
	(void)btn;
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
	GtkListBoxRow *row = gtk_list_box_get_selected_row(ctx->members);
	(void)btn;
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

static void on_rxg_save(GtkButton *btn, gpointer data)
{
	RxgEdit *ctx = data;
	struct cps_rx_group g = ctx->group;
	(void)btn;

	snprintf(g.name, sizeof(g.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	collect_members(ctx, &g);

	if (!ctx->st->session->backend->put_rx_group ||
	    ctx->st->session->backend->put_rx_group(ctx->st->session, &g) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save RX group");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_rx_groups_reload(ctx->st);
}

static void free_rxg_edit(gpointer data, GObject *obj)
{
	RxgEdit *ctx = data;
	(void)obj;
	g_free(ctx->contacts);
	g_free(ctx);
}

static void open_rxg_dialog(AppState *st, const struct cps_rx_group *g, int is_new)
{
	RxgEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	GtkWidget *lists, *avail_box, *mem_box, *mid, *add_btn, *rem_btn;
	GtkWidget *avail_scroll, *mem_scroll;
	struct cps_contact *cts;
	char title[48];
	int nct, cap = 1024;
	int row = 0;

	ctx->st = st;
	ctx->group = *g;

	cts = g_new0(struct cps_contact, (gsize)cap);
	nct = 0;
	if (st->session->backend->list_contacts)
		nct = st->session->backend->list_contacts(st->session, cts, (size_t)cap);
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

	snprintf(title, sizeof(title), "%s RX group %d", is_new ? "Add" : "Edit",
		 g->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 640, 480);
	g_object_weak_ref(G_OBJECT(dialog), free_rxg_edit, ctx);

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
		gtk_editable_set_text(GTK_EDITABLE(ctx->name), g->name);
		gtk_entry_set_max_length(ctx->name, 16);
		gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(ctx->name), 1, row, 1, 1);
	}

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(box), lists);

	avail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(avail_box, TRUE);
	gtk_widget_set_vexpand(avail_box, TRUE);
	gtk_box_append(GTK_BOX(avail_box), gtk_label_new("Available contacts"));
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
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_rxg_add), ctx);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_rxg_remove), ctx);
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

	for (int i = 0; i < g->nmembers && i < CPS_MAX_RXG_MEMBERS; i++) {
		int num = g->members[i];
		if (num >= 1)
			append_contact_row(ctx->members, num, contact_name(ctx, num));
	}
	rebuild_available(ctx);

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	cancel = gtk_button_new_with_label("Cancel");
	save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_rxg_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_rxg_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	struct cps_rx_group *g;
	(void)box;
	if (!row)
		return;
	g = g_object_get_data(G_OBJECT(row), "rx-group");
	if (g)
		open_rxg_dialog(data, g, 0);
}

static void on_add_rxg(GtkButton *btn, gpointer data)
{
	AppState *st = data;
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
	open_rxg_dialog(st, &g, 1);
}

void cps_gtk_rx_groups_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add;
	struct cps_rx_group *groups;
	int n, cap = 256;

	while ((child = gtk_widget_get_first_child(st->rx_groups_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->rx_groups_host), child);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_rx_groups) {
		gtk_box_append(GTK_BOX(st->rx_groups_host),
			       gtk_label_new("RX groups are available for AnyTone codeplugs."));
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
		add = gtk_button_new_with_label("Add RX group");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_rxg), st);
		gtk_box_append(GTK_BOX(toolbar), add);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d RX group%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->rx_groups_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	if (st->session->backend->put_rx_group)
		g_signal_connect(list, "row-activated", G_CALLBACK(on_rxg_row), st);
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
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(groups);
	if (n == 0)
		gtk_box_append(GTK_BOX(st->rx_groups_host),
			       gtk_label_new("No RX groups programmed."));
	gtk_box_append(GTK_BOX(st->rx_groups_host), scroller);
}

void cps_gtk_rx_groups_build(AppState *st)
{
	st->rx_groups_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->rx_groups_host, TRUE);
	gtk_widget_set_vexpand(st->rx_groups_host, TRUE);
	cps_gtk_rx_groups_reload(st);
}
