#include "app.h"
#include "cps_talkgroups.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	AppState *st;
	struct cps_contact contact;
	GtkWidget *detail;
	GtkWidget *empty;
	GtkLabel *heading;
	GtkEntry *name;
	GtkEntry *id;
	GtkEntry *callsign;
	GtkDropDown *type;
	GtkDropDown *mode; /* OpenRTX: DMR / M17 */
	GtkWidget *id_row_label;
	GtkWidget *type_row_label;
	GtkWidget *call_row_label;
	GtkWidget *apply;
	int is_openrtx;
	int loaded;
} ContactEdit;

static void contact_detail_clear(ContactEdit *ctx);
static void contact_detail_load(ContactEdit *ctx, const struct cps_contact *c);
static void select_contact_number(GtkListBox *list, int number);
void cps_gtk_contacts_reload(AppState *st);

static void free_contact_edit(gpointer data)
{
	g_free(data);
}

static void contact_detail_clear(ContactEdit *ctx)
{
	if (!ctx)
		return;
	ctx->loaded = 0;
	memset(&ctx->contact, 0, sizeof(ctx->contact));
	if (ctx->empty)
		gtk_widget_set_visible(ctx->empty, TRUE);
	if (ctx->detail)
		gtk_widget_set_visible(ctx->detail, FALSE);
}

static void contact_sync_mode_visibility(ContactEdit *ctx)
{
	int m17 = 0;

	if (!ctx || !ctx->is_openrtx || !ctx->mode)
		return;
	m17 = gtk_drop_down_get_selected(ctx->mode) == 1;
	if (ctx->id)
		gtk_widget_set_visible(GTK_WIDGET(ctx->id), !m17);
	if (ctx->id_row_label)
		gtk_widget_set_visible(ctx->id_row_label, !m17);
	if (ctx->type)
		gtk_widget_set_visible(GTK_WIDGET(ctx->type), !m17);
	if (ctx->type_row_label)
		gtk_widget_set_visible(ctx->type_row_label, !m17);
	if (ctx->callsign)
		gtk_widget_set_visible(GTK_WIDGET(ctx->callsign), m17);
	if (ctx->call_row_label)
		gtk_widget_set_visible(ctx->call_row_label, m17);
}

static void on_contact_mode_changed(GtkDropDown *dd, GParamSpec *pspec, gpointer data)
{
	(void)dd;
	(void)pspec;
	contact_sync_mode_visibility(data);
}

static void contact_detail_load(ContactEdit *ctx, const struct cps_contact *c)
{
	char heading[64], idbuf[32];
	int m17;

	if (!ctx || !c)
		return;
	ctx->contact = *c;
	ctx->loaded = 1;
	snprintf(heading, sizeof(heading), "Contact %d", c->number);
	gtk_label_set_text(ctx->heading, heading);
	gtk_editable_set_text(GTK_EDITABLE(ctx->name), c->name);
	snprintf(idbuf, sizeof(idbuf), "%u", c->id);
	gtk_editable_set_text(GTK_EDITABLE(ctx->id), idbuf);
	gtk_drop_down_set_selected(ctx->type, (guint)CLAMP(c->type, 0, 2));
	m17 = c->mode == 3 || (c->mode == 0 && c->callsign[0] && !c->id);
	if (ctx->mode)
		gtk_drop_down_set_selected(ctx->mode, m17 ? 1 : 0);
	if (ctx->callsign)
		gtk_editable_set_text(GTK_EDITABLE(ctx->callsign),
				      c->callsign[0] ? c->callsign : "");
	contact_sync_mode_visibility(ctx);
	gtk_widget_set_visible(ctx->empty, FALSE);
	gtk_widget_set_visible(ctx->detail, TRUE);
}

static void select_contact_number(GtkListBox *list, int number)
{
	GtkWidget *child;

	if (!list || number < 1)
		return;
	for (child = gtk_widget_get_first_child(GTK_WIDGET(list)); child;
	     child = gtk_widget_get_next_sibling(child)) {
		struct cps_contact *c;

		if (!GTK_IS_LIST_BOX_ROW(child))
			continue;
		c = g_object_get_data(G_OBJECT(child), "contact");
		if (c && c->number == number) {
			gtk_list_box_select_row(list, GTK_LIST_BOX_ROW(child));
			return;
		}
	}
}

static void on_contact_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	ContactEdit *ctx = data;
	struct cps_contact *c;
	(void)box;

	if (!ctx)
		return;
	if (!row) {
		contact_detail_clear(ctx);
		return;
	}
	c = g_object_get_data(G_OBJECT(row), "contact");
	if (c)
		contact_detail_load(ctx, c);
	else
		contact_detail_clear(ctx);
}

static void on_contact_apply(GtkButton *btn, gpointer data)
{
	ContactEdit *ctx = data;
	struct cps_contact c;
	unsigned long id = 0;
	(void)btn;

	if (!ctx || !ctx->loaded || !ctx->st->session ||
	    !ctx->st->session->backend->put_contact)
		return;
	c = ctx->contact;
	snprintf(c.name, sizeof(c.name), "%s",
		 gtk_editable_get_text(GTK_EDITABLE(ctx->name)));
	if (ctx->is_openrtx && ctx->mode &&
	    gtk_drop_down_get_selected(ctx->mode) == 1) {
		const char *cs = gtk_editable_get_text(GTK_EDITABLE(ctx->callsign));
		c.mode = 3; /* ORX_MODE_M17 */
		c.id = 0;
		c.type = 0;
		snprintf(c.callsign, sizeof(c.callsign), "%s", cs ? cs : "");
	} else {
		sscanf(gtk_editable_get_text(GTK_EDITABLE(ctx->id)), "%lu", &id);
		c.id = (uint32_t)id;
		c.type = (int)gtk_drop_down_get_selected(ctx->type);
		c.mode = ctx->is_openrtx ? 2 : 0; /* ORX_MODE_DMR or unset */
		c.callsign[0] = '\0';
	}

	if (ctx->st->session->backend->put_contact(ctx->st->session, &c) != 0) {
		cps_gtk_toast(ctx->st, "Failed to save contact");
		return;
	}
	cps_gtk_set_dirty(ctx->st, 1);
	cps_gtk_toast(ctx->st, "Contact saved");
	cps_gtk_contacts_reload(ctx->st);
	{
		GtkListBox *list = g_object_get_data(G_OBJECT(ctx->st->contacts_host),
						     "contact-list");
		if (list)
			select_contact_number(list, c.number);
	}
}

static ContactEdit *build_contact_editor(AppState *st)
{
	ContactEdit *ctx = g_malloc0(sizeof(*ctx));
	GtkWidget *scroll, *box, *grid, *actions;
	int row = 0;

	ctx->st = st;
	ctx->is_openrtx = cps_gtk_is_openrtx(st);
	ctx->empty = gtk_label_new("Select a contact to edit, or add a new one.");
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
	g_object_set_data(G_OBJECT(ctx->detail), "detail-scroll", scroll);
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
#define ROW_KEEP(l, w, lab_out)                                                \
	do {                                                                   \
		GtkWidget *_l = gtk_label_new(l);                              \
		gtk_widget_set_halign(_l, GTK_ALIGN_END);                      \
		gtk_grid_attach(GTK_GRID(grid), _l, 0, row, 1, 1);             \
		gtk_grid_attach(GTK_GRID(grid), w, 1, row, 1, 1);             \
		(lab_out) = _l;                                                \
		row++;                                                         \
	} while (0)

	ctx->name = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_max_length(ctx->name, 16);
	gtk_widget_set_hexpand(GTK_WIDGET(ctx->name), TRUE);
	ROW("Name", GTK_WIDGET(ctx->name));
	if (ctx->is_openrtx) {
		ctx->mode = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
			(const char *[]){ "DMR", "M17", NULL }));
		g_signal_connect(ctx->mode, "notify::selected",
				 G_CALLBACK(on_contact_mode_changed), ctx);
		ROW("Mode", GTK_WIDGET(ctx->mode));
	}
	ctx->id = GTK_ENTRY(gtk_entry_new());
	gtk_widget_set_hexpand(GTK_WIDGET(ctx->id), TRUE);
	ROW_KEEP("DMR ID", GTK_WIDGET(ctx->id), ctx->id_row_label);
	ctx->type = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "Private", "Group", "All", NULL }));
	ROW_KEEP("Type", GTK_WIDGET(ctx->type), ctx->type_row_label);
	if (ctx->is_openrtx) {
		ctx->callsign = GTK_ENTRY(gtk_entry_new());
		gtk_entry_set_max_length(ctx->callsign, 9);
		gtk_widget_set_hexpand(GTK_WIDGET(ctx->callsign), TRUE);
		ROW_KEEP("M17 callsign", GTK_WIDGET(ctx->callsign),
			 ctx->call_row_label);
		contact_sync_mode_visibility(ctx);
	}
#undef ROW
#undef ROW_KEEP

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	ctx->apply = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ctx->apply, "suggested-action");
	gtk_widget_set_halign(actions, GTK_ALIGN_END);
	g_signal_connect(ctx->apply, "clicked", G_CALLBACK(on_contact_apply), ctx);
	gtk_box_append(GTK_BOX(actions), ctx->apply);
	gtk_box_append(GTK_BOX(box), actions);
	return ctx;
}

static int find_contact(const struct cps_contact *list, int n, int number,
			struct cps_contact *out)
{
	for (int i = 0; i < n; i++) {
		if (list[i].number == number) {
			*out = list[i];
			return 0;
		}
	}
	return -1;
}

static int swap_contact_slots(AppState *st, int na, int nb)
{
	struct cps_contact *list;
	struct cps_contact a, b;
	int n, cap = 1024;
	const struct cps_backend *be;

	if (!st->session || !st->session->backend || na < 1 || nb < 1 || na == nb)
		return -1;
	be = st->session->backend;
	if (!be->list_contacts || !be->put_contact)
		return -1;
	list = g_new0(struct cps_contact, (gsize)cap);
	n = be->list_contacts(st->session, list, (size_t)cap);
	if (n < 0) {
		g_free(list);
		return -1;
	}
	if (find_contact(list, n, na, &a) != 0 || find_contact(list, n, nb, &b) != 0) {
		g_free(list);
		return -1;
	}
	g_free(list);
	a.number = nb;
	b.number = na;
	if (be->put_contact(st->session, &a) != 0)
		return -1;
	if (be->put_contact(st->session, &b) != 0)
		return -1;
	return 0;
}

static GtkListBoxRow *selected_contact_row(GtkListBox *list)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (!row || !g_object_get_data(G_OBJECT(row), "contact"))
		return NULL;
	return row;
}

static void on_move_contact(AppState *st, int delta)
{
	GtkListBox *list;
	GtkListBoxRow *row, *other;
	struct cps_contact *a, *b;
	int na, nb, idx;

	list = g_object_get_data(G_OBJECT(st->contacts_host), "contact-list");
	if (!list)
		return;
	row = selected_contact_row(list);
	if (!row)
		return;
	idx = gtk_list_box_row_get_index(row);
	other = gtk_list_box_get_row_at_index(list, idx + delta);
	if (!other)
		return;
	a = g_object_get_data(G_OBJECT(row), "contact");
	b = g_object_get_data(G_OBJECT(other), "contact");
	if (!a || !b)
		return;
	na = a->number;
	nb = b->number;
	if (swap_contact_slots(st, na, nb) != 0) {
		cps_gtk_toast(st, "Failed to move contact");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_contacts_reload(st);
	list = g_object_get_data(G_OBJECT(st->contacts_host), "contact-list");
	if (list)
		select_contact_number(list, nb);
	cps_gtk_set_status(st, "Moved contact %04d ↔ %04d", na, nb);
}

static void on_contact_move_up(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_contact(data, -1);
}

static void on_contact_move_down(GtkButton *btn, gpointer data)
{
	(void)btn;
	on_move_contact(data, 1);
}

static GdkContentProvider *on_contact_drag_prepare(GtkDragSource *source, double x, double y,
						   gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
	struct cps_contact *c = g_object_get_data(G_OBJECT(widget), "contact");
	(void)x;
	(void)y;
	(void)data;

	if (!c)
		return NULL;
	return gdk_content_provider_new_typed(G_TYPE_INT, c->number);
}

static gboolean on_contact_drop(GtkDropTarget *target, const GValue *value, double x, double y,
				gpointer data)
{
	AppState *st = data;
	GtkListBox *list =
		GTK_LIST_BOX(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target)));
	GtkListBoxRow *dest;
	struct cps_contact *dc;
	int src_num, dest_num;
	(void)x;

	if (!st || !G_VALUE_HOLDS(value, G_TYPE_INT))
		return FALSE;
	src_num = g_value_get_int(value);
	dest = gtk_list_box_get_row_at_y(list, (int)y);
	if (!dest)
		return FALSE;
	dc = g_object_get_data(G_OBJECT(dest), "contact");
	if (!dc)
		return FALSE;
	dest_num = dc->number;
	if (src_num == dest_num)
		return TRUE;
	if (swap_contact_slots(st, src_num, dest_num) != 0) {
		cps_gtk_toast(st, "Failed to reorder contact");
		return FALSE;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_contacts_reload(st);
	{
		GtkListBox *reloaded =
			g_object_get_data(G_OBJECT(st->contacts_host), "contact-list");
		if (reloaded)
			select_contact_number(reloaded, dest_num);
	}
	cps_gtk_set_status(st, "Moved contact %04d ↔ %04d", src_num, dest_num);
	return TRUE;
}

static void contact_row_enable_drag(GtkWidget *row)
{
	GtkDragSource *src = gtk_drag_source_new();

	gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
	g_signal_connect(src, "prepare", G_CALLBACK(on_contact_drag_prepare), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(src));
}

static void contact_list_enable_drop(GtkWidget *list, AppState *st)
{
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);

	g_signal_connect(target, "drop", G_CALLBACK(on_contact_drop), st);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(target));
}

static void on_add_contact(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	ContactEdit *ctx;
	struct cps_contact list[512];
	struct cps_contact c;
	int n, used[512];
	int num = 1;
	(void)btn;

	if (!st->session || !st->session->backend->list_contacts ||
	    !st->session->backend->put_contact)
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

	ctx = g_object_get_data(G_OBJECT(st->contacts_host), "contact-edit");
	if (!ctx)
		return;
	{
		GtkListBox *list =
			g_object_get_data(G_OBJECT(st->contacts_host), "contact-list");
		if (list)
			gtk_list_box_unselect_all(list);
	}
	contact_detail_load(ctx, &c);
	cps_gtk_toast(st, "New contact pending — edit fields and click Apply");
}

static void import_tg_file_chosen(GObject *src, GAsyncResult *res, gpointer data)
{
	AppState *st = data;
	GFile *file;
	char *path;
	struct cps_talkgroup_db db;
	int n;

	file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	if (!file)
		return;
	path = g_file_get_path(file);
	g_object_unref(file);
	if (!path)
		return;

	cps_tg_init(&db);
	if (cps_tg_load_file(&db, path) != 0) {
		cps_gtk_toast(st, "Could not load talkgroup file");
		g_free(path);
		return;
	}
	g_free(path);
	n = cps_tg_import_contacts(st->session, &db, 0);
	cps_tg_free(&db);
	if (n < 0) {
		cps_gtk_toast(st, "Talkgroup import failed");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_contacts_reload(st);
	cps_gtk_set_status(st, "Imported %d talkgroups", n);
	cps_gtk_toast(st, "Talkgroups imported");
}

static void import_tg_dialog_done(AdwAlertDialog *dlg, GAsyncResult *res, gpointer data)
{
	AppState *st = data;
	const char *resp = adw_alert_dialog_choose_finish(dlg, res);
	char cache[512];
	struct cps_talkgroup_db db;
	int n;

	if (!resp)
		return;
	if (strcmp(resp, "file") == 0) {
		GtkFileDialog *fd = gtk_file_dialog_new();
		GtkFileFilter *filt = gtk_file_filter_new();
		gtk_file_dialog_set_title(fd, "Talkgroups JSON/CSV");
		gtk_file_filter_set_name(filt, "Talkgroups");
		gtk_file_filter_add_pattern(filt, "*.json");
		gtk_file_filter_add_pattern(filt, "*.csv");
		gtk_file_dialog_set_default_filter(fd, filt);
		gtk_file_dialog_open(fd, GTK_WINDOW(st->win), NULL, import_tg_file_chosen,
				     st);
		return;
	}
	if (strcmp(resp, "fetch") != 0 && strcmp(resp, "cache") != 0)
		return;

	if (cps_tg_ensure(cache, sizeof(cache), strcmp(resp, "fetch") == 0, -1, NULL,
			  NULL) != 0) {
		cps_gtk_toast(st, "Could not download BrandMeister talkgroups");
		return;
	}
	cps_tg_init(&db);
	if (cps_tg_load_json(&db, cache) != 0) {
		cps_gtk_toast(st, "Could not parse talkgroup cache");
		return;
	}
	n = cps_tg_import_contacts(st->session, &db, 0);
	cps_tg_free(&db);
	if (n < 0) {
		cps_gtk_toast(st, "Talkgroup import failed");
		return;
	}
	cps_gtk_set_dirty(st, 1);
	cps_gtk_contacts_reload(st);
	cps_gtk_set_status(st, "Imported %d talkgroups", n);
	cps_gtk_toast(st, "Talkgroups imported");
}

static void on_import_talkgroups(GtkButton *btn, gpointer data)
{
	AppState *st = data;
	AdwDialog *dlg;
	(void)btn;

	if (!st->session || !st->session->backend || !st->session->backend->put_contact)
		return;
	dlg = adw_alert_dialog_new("Import talkgroups",
				   "Add BrandMeister talkgroups as DMR group contacts "
				   "(skips IDs already present).");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cache", "Use cache");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "fetch", "Download");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "file", "Choose file…");
	adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "fetch",
						 ADW_RESPONSE_SUGGESTED);
	adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "fetch");
	adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");
	adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(st->win), NULL,
				(GAsyncReadyCallback)import_tg_dialog_done, st);
}

#define CPS_CONTACT_EDITOR_WIDTH 280

static void on_contacts_paned_map(GtkWidget *w, gpointer data)
{
	int width;

	(void)data;
	if (g_object_get_data(G_OBJECT(w), "cps-pos-init"))
		return;
	width = gtk_widget_get_width(w);
	if (width < 100)
		return;
	gtk_paned_set_position(GTK_PANED(w),
			       MAX(width - CPS_CONTACT_EDITOR_WIDTH, 200));
	g_object_set_data(G_OBJECT(w), "cps-pos-init", GINT_TO_POINTER(1));
}

void cps_gtk_contacts_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list, *toolbar, *add, *paned, *right;
	ContactEdit *ctx;
	struct cps_contact *contacts;
	int n, cap = 1024, keep = 0;
	static const char *types[] = { "Private", "Group", "All" };
	static const CpsGtkCol cols[] = {
		{ "#", 5, 0.0f, 0 },
		{ "Name", 16, 0.0f, 1 },
		{ "ID / Call", 12, 1.0f, 0 },
		{ "Type", 8, 0.0f, 0 },
	};
	const int ncols = (int)G_N_ELEMENTS(cols);

	ctx = g_object_get_data(G_OBJECT(st->contacts_host), "contact-edit");
	if (ctx && ctx->loaded)
		keep = ctx->contact.number;

	while ((child = gtk_widget_get_first_child(st->contacts_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->contacts_host), child);
	g_object_set_data(G_OBJECT(st->contacts_host), "contact-edit", NULL);
	g_object_set_data(G_OBJECT(st->contacts_host), "contact-list", NULL);

	if (!st->session || !st->session->backend || !st->session->backend->list_contacts) {
		gtk_box_append(GTK_BOX(st->contacts_host),
			       gtk_label_new("Contacts require a codeplug with contact support."));
		return;
	}

	contacts = g_new0(struct cps_contact, (gsize)cap);
	n = st->session->backend->list_contacts(st->session, contacts, (size_t)cap);
	if (n < 0) {
		n = 0;
		cps_gtk_set_status(st, "Contacts unavailable — try Read from radio");
	}

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	if (st->session->backend->put_contact) {
		GtkWidget *up, *down, *hint, *imp;
		add = gtk_button_new_with_label("Add contact");
		gtk_widget_add_css_class(add, "suggested-action");
		g_signal_connect(add, "clicked", G_CALLBACK(on_add_contact), st);
		gtk_box_append(GTK_BOX(toolbar), add);
		imp = gtk_button_new_with_label("Import talkgroups");
		g_signal_connect(imp, "clicked", G_CALLBACK(on_import_talkgroups), st);
		gtk_box_append(GTK_BOX(toolbar), imp);
		up = gtk_button_new_with_label("Move up");
		down = gtk_button_new_with_label("Move down");
		hint = gtk_label_new("or drag rows");
		g_signal_connect(up, "clicked", G_CALLBACK(on_contact_move_up), st);
		g_signal_connect(down, "clicked", G_CALLBACK(on_contact_move_down), st);
		gtk_box_append(GTK_BOX(toolbar), up);
		gtk_box_append(GTK_BOX(toolbar), down);
		gtk_widget_add_css_class(hint, "dim-label");
		gtk_box_append(GTK_BOX(toolbar), hint);
	}
	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d contact%s", n, n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(toolbar), gtk_label_new(summary));
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(toolbar),
			       gtk_label_new("No contacts — click Add contact."));
	gtk_box_append(GTK_BOX(st->contacts_host), toolbar);

	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_shrink_start_child(GTK_PANED(paned), TRUE);
	gtk_paned_set_resize_end_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	g_signal_connect(paned, "map", G_CALLBACK(on_contacts_paned_map), NULL);
	gtk_box_append(GTK_BOX(st->contacts_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_widget_set_hexpand(scroller, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroller),
							FALSE);
	gtk_widget_set_size_request(scroller, 280, -1);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(list, "boxed-list");
	g_object_set_data(G_OBJECT(st->contacts_host), "contact-list", list);
	if (st->session->backend->put_contact)
		contact_list_enable_drop(list, st);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	ctx = build_contact_editor(st);
	g_object_set_data_full(G_OBJECT(st->contacts_host), "contact-edit", ctx,
			       free_contact_edit);
	right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(right, FALSE);
	gtk_widget_set_halign(right, GTK_ALIGN_START);
	gtk_widget_set_vexpand(right, TRUE);
	gtk_widget_set_size_request(right, CPS_CONTACT_EDITOR_WIDTH, -1);
	gtk_box_append(GTK_BOX(right), ctx->empty);
	gtk_box_append(GTK_BOX(right), ctx->detail);
	gtk_paned_set_end_child(GTK_PANED(paned), right);

	if (st->session->backend->put_contact)
		g_signal_connect(list, "row-selected", G_CALLBACK(on_contact_selected),
				 ctx);

	cps_gtk_table_list_header(GTK_LIST_BOX(list), cols, ncols);

	for (int i = 0; i < n; i++) {
		struct cps_contact *copy = g_memdup2(&contacts[i], sizeof(contacts[i]));
		char num[8], idbuf[16];
		const char *cells[4];
		GtkWidget *row;
		int is_m17 = contacts[i].mode == 3 ||
			     (contacts[i].callsign[0] && !contacts[i].id);

		snprintf(num, sizeof(num), "%04d", contacts[i].number);
		if (is_m17)
			snprintf(idbuf, sizeof(idbuf), "%s",
				 contacts[i].callsign[0] ? contacts[i].callsign
							 : "(M17)");
		else
			snprintf(idbuf, sizeof(idbuf), "%u", contacts[i].id);
		cells[0] = num;
		cells[1] = contacts[i].name[0] ? contacts[i].name : "(unnamed)";
		cells[2] = idbuf;
		cells[3] = is_m17 ? "M17"
				  : ((contacts[i].type >= 0 && contacts[i].type <= 2)
					     ? types[contacts[i].type]
					     : "?");

		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
					  cps_gtk_table_row(cols, cells, ncols, 0));
		g_object_set_data_full(G_OBJECT(row), "contact", copy, g_free);
		if (st->session->backend->put_contact)
			contact_row_enable_drag(row);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	g_free(contacts);

	if (keep > 0)
		select_contact_number(GTK_LIST_BOX(list), keep);
	else {
		GtkWidget *c;
		for (c = gtk_widget_get_first_child(list); c;
		     c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_LIST_BOX_ROW(c) &&
			    g_object_get_data(G_OBJECT(c), "contact")) {
				gtk_list_box_select_row(GTK_LIST_BOX(list),
							GTK_LIST_BOX_ROW(c));
				break;
			}
		}
	}
}

void cps_gtk_contacts_build(AppState *st)
{
	st->contacts_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->contacts_host, TRUE);
	gtk_widget_set_vexpand(st->contacts_host, TRUE);
	cps_gtk_contacts_reload(st);
}
