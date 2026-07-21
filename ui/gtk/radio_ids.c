#include "app.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	AppState *st;
	struct cps_radio_id rid;
	GtkWindow *dialog;
	GtkEntry *name;
	GtkEntry *id;
} RadioIdEdit;

static void on_radio_id_save(GtkButton *btn, gpointer data)
{
	RadioIdEdit *ctx = data;
	struct cps_radio_id r = ctx->rid;
	unsigned long id = 0;
	(void)btn;

	snprintf(r.name, sizeof(r.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->id)), "%lu", &id);
	r.id = (uint32_t)id;

	if (!ctx->st->session->backend->put_radio_id ||
	    ctx->st->session->backend->put_radio_id(ctx->st->session, &r) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save radio ID");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	gtk_window_destroy(ctx->dialog);
	cps_gtk_radio_ids_reload(ctx->st);
}

static void free_radio_id_edit(gpointer data, GObject *obj)
{
	(void)obj;
	g_free(data);
}

static void open_radio_id_dialog(AppState *st, const struct cps_radio_id *r, int is_new)
{
	RadioIdEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *dialog, *box, *grid, *actions, *cancel, *save;
	char title[48], idbuf[32];
	int row = 0;

	ctx->st = st;
	ctx->rid = *r;
	snprintf(title, sizeof(title), "%s radio ID %d", is_new ? "Add" : "Edit",
		 r->number);
	dialog = gtk_window_new();
	ctx->dialog = GTK_WINDOW(dialog);
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(st->win));
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	g_object_weak_ref(G_OBJECT(dialog), free_radio_id_edit, ctx);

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
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), r->name);
	gtk_entry_set_max_length(ctx->name, 16);
	ROW("Name", GTK_WIDGET(ctx->name));
	ctx->id = GTK_ENTRY(gtk_entry_new());
	snprintf(idbuf, sizeof(idbuf), "%u", r->id);
	gtk_editable_set_text(GTK_EDITABLE(ctx->id), idbuf);
	ROW("DMR ID", GTK_WIDGET(ctx->id));
#undef ROW

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	cancel = gtk_button_new_with_label("Cancel");
	save = gtk_button_new_with_label("Save");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "suggested-action");
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy),
				 dialog);
	g_signal_connect(save, "clicked", G_CALLBACK(on_radio_id_save), ctx);
	gtk_box_append(GTK_BOX(actions), cancel);
	gtk_box_append(GTK_BOX(actions), save);
	gtk_box_append(GTK_BOX(box), actions);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void on_radio_id_row(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	struct cps_radio_id *r;
	(void)box;
	if (!row)
		return;
	r = g_object_get_data(G_OBJECT(row), "radio-id");
	if (r)
		open_radio_id_dialog(data, r, 0);
}

static void on_add_radio_id(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	struct cps_radio_id list[256];
	struct cps_radio_id r;
	int n, slot_used[251];
	int num = 1;
	(void)btn;

	if (!st->session || !st->session->backend->list_radio_ids)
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
	open_radio_id_dialog(st, &r, 1);
}

void cps_gtk_radio_ids_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add;
	struct cps_radio_id *ids;
	int n, cap = 256;

	while ((child = gtk_widget_get_first_child(st->radio_ids_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->radio_ids_host), child);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->list_radio_ids) {
		gtk_box_append(GTK_BOX(st->radio_ids_host),
			       gtk_label_new("Radio IDs are available for AnyTone codeplugs."));
		return;
	}

	ids = g_new0(struct cps_radio_id, (gsize)cap);
	n = st->session->backend->list_radio_ids(st->session, ids, (size_t)cap);
	if (n < 0) {
		g_free(ids);
		gtk_box_append(GTK_BOX(st->radio_ids_host),
			       gtk_label_new("Could not load radio IDs."));
		return;
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	add = gtk_button_new_with_label("Add radio ID");
	gtk_widget_add_css_class(add, "suggested-action");
	g_signal_connect(add, "clicked", G_CALLBACK(on_add_radio_id), st);
	gtk_box_append(GTK_BOX(toolbar), add);
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d radio ID%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	gtk_box_append(GTK_BOX(st->radio_ids_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	g_signal_connect(list, "row-activated", G_CALLBACK(on_radio_id_row), st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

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
			gtk_list_box_append(GTK_LIST_BOX(list), row);
		}
	}
	g_free(ids);
	gtk_box_append(GTK_BOX(st->radio_ids_host), scroller);
}

void cps_gtk_radio_ids_build(AppState *st)
{
	st->radio_ids_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->radio_ids_host, TRUE);
	gtk_widget_set_vexpand(st->radio_ids_host, TRUE);
	cps_gtk_radio_ids_reload(st);
}
