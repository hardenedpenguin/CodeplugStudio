#include "app.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	AppState *st;
	cJSON *root; /* owned optional_settings object */
	GtkDropDown *section;
	GtkWidget *fields_host;
	GtkWidget *apply;
	char **section_names;
	int nsections;
	/* Parallel field widgets for current section object */
	char **field_keys;
	GtkWidget **field_widgets;
	int nfields;
} OptionalPage;

static void free_field_editors(OptionalPage *page)
{
	g_free(page->field_keys);
	g_free(page->field_widgets);
	page->field_keys = NULL;
	page->field_widgets = NULL;
	page->nfields = 0;
}

static void clear_fields_host(OptionalPage *page)
{
	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(page->fields_host)) != NULL)
		gtk_box_remove(GTK_BOX(page->fields_host), child);
	free_field_editors(page);
}

static void rebuild_section_fields(OptionalPage *page)
{
	guint sel;
	cJSON *section;
	GtkWidget *cols, *left, *right;
	int n = 0;
	int cap = 0;

	clear_fields_host(page);
	if (!page->root || page->nsections == 0)
		return;

	sel = gtk_drop_down_get_selected(page->section);
	if (sel >= (guint)page->nsections)
		return;
	section = cJSON_GetObjectItemCaseSensitive(page->root, page->section_names[sel]);
	if (!section) {
		gtk_box_append(GTK_BOX(page->fields_host),
			       gtk_label_new("Section missing from optional settings."));
		return;
	}
	if (cJSON_IsArray(section)) {
		gtk_box_append(
			GTK_BOX(page->fields_host),
			gtk_label_new(
				"This section is a bank/array. Edit via JSON export/import for now."));
		return;
	}
	if (!cJSON_IsObject(section)) {
		gtk_box_append(GTK_BOX(page->fields_host),
			       gtk_label_new("Unsupported section type."));
		return;
	}

	for (cJSON *it = section->child; it; it = it->next)
		cap++;
	page->field_keys = g_new0(char *, (gsize)(cap > 0 ? cap : 1));
	page->field_widgets = g_new0(GtkWidget *, (gsize)(cap > 0 ? cap : 1));

	cols = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 28);
	gtk_widget_set_hexpand(cols, TRUE);
	left = gtk_grid_new();
	right = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(left), 8);
	gtk_grid_set_column_spacing(GTK_GRID(left), 12);
	gtk_grid_set_row_spacing(GTK_GRID(right), 8);
	gtk_grid_set_column_spacing(GTK_GRID(right), 12);
	gtk_widget_set_hexpand(left, TRUE);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_box_append(GTK_BOX(cols), left);
	gtk_box_append(GTK_BOX(cols), right);
	gtk_box_append(GTK_BOX(page->fields_host), cols);

	for (cJSON *it = section->child; it; it = it->next) {
		GtkWidget *grid, *label, *editor;
		char buf[64];
		int grid_row;

		if (!it->string)
			continue;

		grid = (n % 2 == 0) ? left : right;
		grid_row = n / 2;

		label = gtk_label_new(it->string);
		gtk_widget_set_halign(label, GTK_ALIGN_END);
		gtk_label_set_wrap(GTK_LABEL(label), TRUE);
		gtk_label_set_xalign(GTK_LABEL(label), 1.0f);
		gtk_widget_set_size_request(label, 140, -1);
		gtk_grid_attach(GTK_GRID(grid), label, 0, grid_row, 1, 1);

		if (cJSON_IsBool(it)) {
			editor = gtk_drop_down_new_from_strings(
				(const char *[]){ "No", "Yes", NULL });
			gtk_drop_down_set_selected(GTK_DROP_DOWN(editor),
						   cJSON_IsTrue(it) ? 1 : 0);
		} else if (cJSON_IsNumber(it)) {
			editor = gtk_entry_new();
			snprintf(buf, sizeof(buf), "%.10g", it->valuedouble);
			gtk_editable_set_text(GTK_EDITABLE(editor), buf);
		} else if (cJSON_IsString(it)) {
			editor = gtk_entry_new();
			gtk_editable_set_text(GTK_EDITABLE(editor),
					      it->valuestring ? it->valuestring : "");
		} else {
			editor = gtk_label_new("(nested — use JSON export)");
		}

		gtk_widget_set_hexpand(editor, TRUE);
		gtk_grid_attach(GTK_GRID(grid), editor, 1, grid_row, 1, 1);
		page->field_keys[page->nfields] = it->string;
		page->field_widgets[page->nfields] = editor;
		page->nfields++;
		n++;
	}

	if (page->nfields == 0)
		gtk_box_append(GTK_BOX(page->fields_host),
			       gtk_label_new("No editable fields in this section."));
}

static void on_section_changed(GObject *obj, GParamSpec *pspec, gpointer data)
{
	(void)obj;
	(void)pspec;
	rebuild_section_fields(data);
}

static void on_optional_apply(GtkButton *btn, gpointer data)
{
	OptionalPage *page = data;
	AppState *st = page->st;
	guint sel;
	cJSON *section;
	char *printed;
	(void)btn;

	if (!st->session || !st->session->backend->put_optional_json || !page->root)
		return;
	if (page->nsections == 0)
		return;

	sel = gtk_drop_down_get_selected(page->section);
	if (sel >= (guint)page->nsections)
		return;
	section = cJSON_GetObjectItemCaseSensitive(page->root, page->section_names[sel]);
	if (!section || !cJSON_IsObject(section)) {
		cps_gtk_toast(st, "This section cannot be edited here");
		return;
	}

	for (int i = 0; i < page->nfields; i++) {
		cJSON *old = cJSON_GetObjectItemCaseSensitive(section, page->field_keys[i]);
		GtkWidget *w = page->field_widgets[i];
		const char *text;

		if (!old || !w)
			continue;
		if (GTK_IS_DROP_DOWN(w) && cJSON_IsBool(old)) {
			cJSON_SetBoolValue(old, gtk_drop_down_get_selected(GTK_DROP_DOWN(w)) ? 1 : 0);
		} else if (GTK_IS_EDITABLE(w) && cJSON_IsNumber(old)) {
			double v = 0;
			text = gtk_editable_get_text(GTK_EDITABLE(w));
			if (sscanf(text, "%lf", &v) == 1)
				cJSON_SetNumberValue(old, v);
		} else if (GTK_IS_EDITABLE(w) && cJSON_IsString(old)) {
			text = gtk_editable_get_text(GTK_EDITABLE(w));
			cJSON_SetValuestring(old, text ? text : "");
		}
	}

	printed = cJSON_PrintUnformatted(page->root);
	if (!printed) {
		cps_gtk_toast(st, "Failed to serialize optional settings");
		return;
	}
	if (st->session->backend->put_optional_json(st->session, printed) != 0) {
		free(printed);
		cps_gtk_toast(st, "Failed to save optional settings");
		return;
	}
	free(printed);
	cps_gtk_set_dirty(st, 1);
	cps_gtk_toast(st, "Optional settings updated");
}

static void free_optional_page(gpointer data)
{
	OptionalPage *page = data;
	if (!page)
		return;
	cJSON_Delete(page->root);
	if (page->section_names) {
		for (int i = 0; i < page->nsections; i++)
			g_free(page->section_names[i]);
		g_free(page->section_names);
	}
	free_field_editors(page);
	g_free(page);
}

static int section_sort_key(const char *name)
{
	/* Prefer APRS/GPS/Boot/General near the top of the dropdown. */
	if (g_ascii_strncasecmp(name, "APRS", 4) == 0)
		return 0;
	if (g_ascii_strncasecmp(name, "GPS", 3) == 0)
		return 1;
	if (g_ascii_strncasecmp(name, "Boot", 4) == 0)
		return 2;
	if (g_ascii_strncasecmp(name, "General", 7) == 0)
		return 3;
	if (g_ascii_strncasecmp(name, "Roaming", 7) == 0)
		return 4;
	return 50;
}

static int cmp_sections(const void *a, const void *b)
{
	const char *sa = *(const char *const *)a;
	const char *sb = *(const char *const *)b;
	int ka = section_sort_key(sa);
	int kb = section_sort_key(sb);
	if (ka != kb)
		return ka - kb;
	return g_ascii_strcasecmp(sa, sb);
}

void cps_gtk_optional_reload(AppState *st)
{
	GtkWidget *child;
	OptionalPage *page;
	char *json = NULL;
	cJSON *root;
	GtkStringList *model;
	GtkWidget *toolbar, *scroller, *hint;
	int n = 0;

	while ((child = gtk_widget_get_first_child(st->optional_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->optional_host), child);

	if (!st->session || !st->session->backend ||
	    !st->session->backend->get_optional_json) {
		gtk_box_append(GTK_BOX(st->optional_host),
			       gtk_label_new("Radio settings (APRS/GPS/Boot/…) need an AnyTone codeplug."));
		return;
	}

	if (st->session->backend->get_optional_json(st->session, &json) != 0 || !json) {
		gtk_box_append(
			GTK_BOX(st->optional_host),
			gtk_label_new(
				"Could not load AnyTone settings schema.\n"
				"From a build tree the schemas live in backends/anytone/schema/.\n"
				"Or set CODEPLUG_STUDIO_SCHEMA to that directory,\n"
				"or install the package (share/codeplug-studio/schema/anytone/)."));
		return;
	}

	root = cJSON_Parse(json);
	free(json);
	if (!root || !cJSON_IsObject(root)) {
		cJSON_Delete(root);
		gtk_box_append(GTK_BOX(st->optional_host),
			       gtk_label_new("Optional settings JSON was invalid."));
		return;
	}

	page = g_malloc0(sizeof(*page));
	page->st = st;
	page->root = root;
	g_object_set_data_full(G_OBJECT(st->optional_host), "optional-page", page,
			       free_optional_page);

	for (cJSON *it = root->child; it; it = it->next) {
		if (it->string)
			n++;
	}
	page->nsections = n;
	page->section_names = g_new0(char *, (gsize)(n > 0 ? n : 1));
	n = 0;
	for (cJSON *it = root->child; it; it = it->next) {
		if (!it->string)
			continue;
		page->section_names[n++] = g_strdup(it->string);
	}
	page->nsections = n;
	if (n > 1)
		qsort(page->section_names, (size_t)n, sizeof(char *), cmp_sections);

	hint = gtk_label_new(
		"AnyTone radio settings (General, Boot, APRS, GPS, roaming, …). "
		"Pick a section below. Object fields are editable here; bank/array "
		"sections still need JSON export.");
	gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
	gtk_widget_set_margin_bottom(hint, 8);
	gtk_box_append(GTK_BOX(st->optional_host), hint);

	toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_margin_bottom(toolbar, 8);
	model = gtk_string_list_new(NULL);
	for (int i = 0; i < page->nsections; i++)
		gtk_string_list_append(model, page->section_names[i]);
	page->section = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(model), NULL));
	gtk_widget_set_hexpand(GTK_WIDGET(page->section), TRUE);
	g_signal_connect(page->section, "notify::selected", G_CALLBACK(on_section_changed),
			 page);
	page->apply = gtk_button_new_with_label("Apply section");
	gtk_widget_add_css_class(page->apply, "suggested-action");
	g_signal_connect(page->apply, "clicked", G_CALLBACK(on_optional_apply), page);
	gtk_box_append(GTK_BOX(toolbar), GTK_WIDGET(page->section));
	gtk_box_append(GTK_BOX(toolbar), page->apply);
	gtk_box_append(GTK_BOX(st->optional_host), toolbar);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	page->fields_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_top(page->fields_host, 4);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), page->fields_host);
	gtk_box_append(GTK_BOX(st->optional_host), scroller);

	if (page->nsections > 0)
		gtk_drop_down_set_selected(page->section, 0);
	rebuild_section_fields(page);
}

void cps_gtk_optional_build(AppState *st)
{
	st->optional_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->optional_host, TRUE);
	gtk_widget_set_vexpand(st->optional_host, TRUE);
	cps_gtk_optional_reload(st);
}
