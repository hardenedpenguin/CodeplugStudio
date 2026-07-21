#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	AppState *st;
	struct cps_contact contact;
	GtkWindow *dialog;
	GtkEntry *name;
	GtkEntry *id;
	GtkDropDown *type;
} ContactEdit;

static void on_contact_save(GtkButton *btn, gpointer data)
{
	ContactEdit *ctx = data;
	struct cps_contact c = ctx->contact;
	unsigned long id = 0;
	(void)btn;

	snprintf(c.name, sizeof(c.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->id)), "%lu", &id);
	c.id = (uint32_t)id;
	c.type = (int)gtk_drop_down_get_selected(ctx->type);

	if (!ctx->st->session->backend->put_contact ||
	    ctx->st->session->backend->put_contact(ctx->st->session, &c) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save contact");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_contacts_reload(ctx->st);
}

static void free_contact_edit(gpointer data, GObject *obj)
{
	(void)obj;
	g_free(data);
}

static void open_contact_dialog(AppState *st, const struct cps_contact *c, int is_new)
{
	ContactEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	char title[48], idbuf[32];
	int row = 0;

	ctx->st = st;
	ctx->contact = *c;
	snprintf(title, sizeof(title), "%s contact %d", is_new ? "Add" : "Edit", c->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	g_object_weak_ref(G_OBJECT(dialog), free_contact_edit, ctx);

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

	ctx->name = GTK_ENTRY(gtk_entry_new());
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), c->name);
	gtk_entry_set_max_length(ctx->name, 16);
	ROW("Name", GTK_WIDGET(ctx->name));
	ctx->id = GTK_ENTRY(gtk_entry_new());
	snprintf(idbuf, sizeof(idbuf), "%u", c->id);
	gtk_editable_set_text(GTK_EDITABLE(ctx->id), idbuf);
	ROW("DMR ID", GTK_WIDGET(ctx->id));
	ctx->type = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "Private", "Group", "All", NULL }));
	gtk_drop_down_set_selected(ctx->type, (guint)CLAMP(c->type, 0, 2));
	ROW("Type", GTK_WIDGET(ctx->type));
#undef ROW

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	cancel = gtk_button_new_with_label("Cancel");
	save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_contact_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_contact_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	struct cps_contact *c;
	(void)box;
	if (!row)
		return;
	c = g_object_get_data(G_OBJECT(row), "contact");
	if (c)
		open_contact_dialog(data, c, 0);
}

static void on_add_contact(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	struct cps_contact list[512];
	struct cps_contact c;
	int n, used[512];
	int num = 1;
	(void)btn;

	if (!st->session || !st->session->backend->list_contacts)
		return;
	memset(used, 0, sizeof(used));
	n = st->session->backend->list_contacts(st->session, list, 512);
	if (n < 0)
		n = 0;
	for (int i = 0; i < n; i++) {
		if (list[i].number >= 1 && list[i].number < 512)
			used[list[i].number] = 1;
	}
	while (num < 512 && used[num])
		num++;
	memset(&c, 0, sizeof(c));
	c.number = num;
	snprintf(c.name, sizeof(c.name), "Contact %d", num);
	c.type = 1;
	open_contact_dialog(st, &c, 1);
}

void cps_gtk_contacts_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add;
	struct cps_contact *contacts;
	int n, cap = 1024;
	static const char *types[] = { "Private", "Group", "All" };
	static const CpsGtkCol cols[] = {
		{ "#", 5, 0.0f, 0 },
		{ "Name", 16, 0.0f, 1 },
		{ "DMR ID", 12, 1.0f, 0 },
		{ "Type", 8, 0.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	while ((child = gtk_widget_get_first_child(st->contacts_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->contacts_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->list_contacts) {
		gtk_box_append(GTK_BOX(st->contacts_host),
			       gtk_label_new("Contacts are available for AnyTone codeplugs."));
		return;
	}

	contacts = g_new0(struct cps_contact, (gsize)cap);
	n = st->session->backend->list_contacts(st->session, contacts, (size_t)cap);
	if (n < 0) {
		g_free(contacts);
		gtk_box_append(GTK_BOX(st->contacts_host),
			       gtk_label_new("Could not load contacts."));
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	add = gtk_button_new_with_label("Add contact");
	gtk_widget_add_css_class(add, "suggested-action");
	g_signal_connect(add, "clicked", G_CALLBACK(on_add_contact), st);
	gtk_box_append(GTK_BOX(toolbar), add);
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d contact%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->contacts_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	g_signal_connect(list, "row-activated", G_CALLBACK(on_contact_row), st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_contact *copy = g_memdup2(&contacts[i], sizeof(contacts[i]));
		char num[8], idbuf[16];
		const char *cells[4];
		GtkWidget *row;

		snprintf(num, sizeof(num), "%04d", contacts[i].number);
		snprintf(idbuf, sizeof(idbuf), "%u", contacts[i].id);
		cells[0] = num;
		cells[1] = contacts[i].name[0] ? contacts[i].name : "(unnamed)";
		cells[2] = idbuf;
		cells[3] = (contacts[i].type >= 0 && contacts[i].type <= 2)
				   ? types[contacts[i].type]
				   : "?";

		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
					  cps_gtk_table_row(cols, cells, ncols, 0));
		g_object_set_data_full(G_OBJECT(row), "contact", copy, g_free);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	g_free(contacts);
	gtk_box_append(GTK_BOX(st->contacts_host), scroller);
}

void cps_gtk_contacts_build(AppState *st)
{
	st->contacts_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->contacts_host, TRUE);
	gtk_widget_set_vexpand(st->contacts_host, TRUE);
	cps_gtk_contacts_reload(st);
}
