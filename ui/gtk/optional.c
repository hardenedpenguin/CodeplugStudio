#include "app.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* AnyTone roaming zone member slots: 0xff = empty (qdmr RoamingZoneElement). */
#define ROAM_UNUSED 255
#define ROAM_ZONE_MAX_MEMBERS 64

typedef struct {
	AppState *st;
	cJSON *root; /* owned optional_settings object */
	GtkDropDown *section;
	GtkWidget *fields_host;
	GtkWidget *apply;
	char **section_names;
	int nsections;
	/* Parallel field widgets for current section object / bank element */
	char **field_keys;
	GtkWidget **field_widgets;
	int nfields;
	/* Bank/array editing */
	int is_bank;
	int bank_index;
	GtkListBox *bank_list;
	GtkWidget *bank_detail; /* right pane for selected slot fields */
	/* Roaming zone dual-list (when section == "Roaming zone") */
	int is_roaming_zone;
	GtkEntry *zone_name;
	GtkListBox *zone_available;
	GtkListBox *zone_members;
	int zone_max_members;
} OptionalPage;

static void free_field_editors(OptionalPage *page)
{
	g_free(page->field_keys);
	g_free(page->field_widgets);
	page->field_keys = NULL;
	page->field_widgets = NULL;
	page->nfields = 0;
	page->is_roaming_zone = 0;
	page->zone_name = NULL;
	page->zone_available = NULL;
	page->zone_members = NULL;
	page->zone_max_members = 0;
}

static void clear_fields_host(OptionalPage *page)
{
	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(page->fields_host)) != NULL)
		gtk_box_remove(GTK_BOX(page->fields_host), child);
	free_field_editors(page);
	page->bank_list = NULL;
	page->bank_detail = NULL;
	page->is_bank = 0;
	page->bank_index = -1;
}

static cJSON *section_enum_choices(OptionalPage *page, const char *section_name)
{
	cJSON *meta, *sec;

	if (!page->root || !section_name)
		return NULL;
	meta = cJSON_GetObjectItemCaseSensitive(page->root, "__meta");
	if (!meta || !cJSON_IsObject(meta))
		return NULL;
	sec = cJSON_GetObjectItemCaseSensitive(meta, section_name);
	return (sec && cJSON_IsObject(sec)) ? sec : NULL;
}

static const char *current_section_name(OptionalPage *page)
{
	guint sel;

	if (!page || page->nsections == 0)
		return NULL;
	sel = gtk_drop_down_get_selected(page->section);
	if (sel >= (guint)page->nsections)
		return NULL;
	return page->section_names[sel];
}

static GtkWidget *enum_dropdown_from_choices(cJSON *choices, const char *selected)
{
	int n = cJSON_GetArraySize(choices);
	const char **labels;
	int sel = 0;
	GtkWidget *editor;
	int i = 0;

	if (n <= 0)
		return NULL;
	labels = g_new0(const char *, (gsize)n + 1);
	for (cJSON *it = choices->child; it; it = it->next) {
		if (!cJSON_IsString(it) || !it->valuestring)
			continue;
		if (selected && strcmp(it->valuestring, selected) == 0)
			sel = i;
		labels[i++] = it->valuestring;
	}
	labels[i] = NULL;
	if (i == 0) {
		g_free(labels);
		return NULL;
	}
	editor = gtk_drop_down_new_from_strings(labels);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(editor), (guint)sel);
	g_free(labels);
	return editor;
}

static void fill_object_editors(OptionalPage *page, cJSON *obj, GtkWidget *host)
{
	GtkWidget *cols, *left, *right;
	cJSON *enums;
	cJSON *units = NULL;
	int n = 0;
	int cap = 0;

	enums = section_enum_choices(page, current_section_name(page));
	if (enums)
		units = cJSON_GetObjectItemCaseSensitive(enums, "__units__");
	for (cJSON *it = obj->child; it; it = it->next) {
		if (it->string && strncmp(it->string, "__", 2) == 0)
			continue;
		cap++;
	}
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
	gtk_box_append(GTK_BOX(host), cols);

	for (cJSON *it = obj->child; it; it = it->next) {
		GtkWidget *grid, *label, *editor;
		char buf[64];
		char labuf[96];
		int grid_row;
		cJSON *choices = NULL;
		cJSON *unit = NULL;

		if (!it->string || strncmp(it->string, "__", 2) == 0)
			continue;

		grid = (n % 2 == 0) ? left : right;
		grid_row = n / 2;

		if (units && cJSON_IsObject(units))
			unit = cJSON_GetObjectItemCaseSensitive(units, it->string);
		if (unit && cJSON_IsString(unit) && unit->valuestring && unit->valuestring[0])
			snprintf(labuf, sizeof(labuf), "%s (%s)", it->string, unit->valuestring);
		else
			snprintf(labuf, sizeof(labuf), "%s", it->string);
		label = gtk_label_new(labuf);
		gtk_widget_set_halign(label, GTK_ALIGN_END);
		gtk_label_set_wrap(GTK_LABEL(label), TRUE);
		gtk_label_set_xalign(GTK_LABEL(label), 1.0f);
		gtk_widget_set_size_request(label, 140, -1);
		gtk_grid_attach(GTK_GRID(grid), label, 0, grid_row, 1, 1);

		if (enums) {
			choices = cJSON_GetObjectItemCaseSensitive(enums, it->string);
			if (choices && !cJSON_IsArray(choices))
				choices = NULL; /* skip __units__ object */
		}

		if (choices && cJSON_IsArray(choices) && cJSON_IsString(it)) {
			editor = enum_dropdown_from_choices(
				choices, it->valuestring ? it->valuestring : "");
			if (!editor) {
				editor = gtk_entry_new();
				gtk_editable_set_text(GTK_EDITABLE(editor),
						      it->valuestring ? it->valuestring : "");
			}
		} else if (cJSON_IsBool(it)) {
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
			editor = gtk_label_new("(nested — skip)");
		}

		gtk_widget_set_hexpand(editor, TRUE);
		gtk_grid_attach(GTK_GRID(grid), editor, 1, grid_row, 1, 1);
		page->field_keys[page->nfields] = it->string;
		page->field_widgets[page->nfields] = editor;
		page->nfields++;
		n++;
	}

	if (page->nfields == 0)
		gtk_box_append(GTK_BOX(host),
			       gtk_label_new("No editable fields in this item."));
}

static void apply_fields_to_object(OptionalPage *page, cJSON *obj)
{
	for (int i = 0; i < page->nfields; i++) {
		cJSON *old = cJSON_GetObjectItemCaseSensitive(obj, page->field_keys[i]);
		GtkWidget *w = page->field_widgets[i];
		const char *text;

		if (!old || !w)
			continue;
		if (GTK_IS_DROP_DOWN(w) && cJSON_IsBool(old)) {
			cJSON_SetBoolValue(old,
					   gtk_drop_down_get_selected(GTK_DROP_DOWN(w)) ? 1
											: 0);
		} else if (GTK_IS_DROP_DOWN(w) && cJSON_IsString(old)) {
			GtkStringObject *so = gtk_drop_down_get_selected_item(GTK_DROP_DOWN(w));
			const char *label =
				so ? gtk_string_object_get_string(so) : NULL;
			cJSON_SetValuestring(old, label ? label : "");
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
}

static void sync_roaming_bitmap(OptionalPage *page, const char *section_name, int index)
{
	cJSON *bmp = NULL;
	char key[64];
	cJSON *bit;

	if (!page->root || index < 0)
		return;
	if (g_ascii_strcasecmp(section_name, "Roaming channel") == 0) {
		bmp = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming channel bitmap");
		snprintf(key, sizeof(key), "Roaming channel bit [%d]", index);
	} else if (g_ascii_strcasecmp(section_name, "Roaming zone") == 0) {
		bmp = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming zone bitmap");
		snprintf(key, sizeof(key), "Roaming zone enable bit [%d]", index);
	} else {
		return;
	}
	if (!bmp || !cJSON_IsObject(bmp))
		return;
	bit = cJSON_GetObjectItemCaseSensitive(bmp, key);
	if (bit && cJSON_IsNumber(bit))
		cJSON_SetNumberValue(bit, 1);
}

static const char *bank_item_label(cJSON *item, int index, char *buf, size_t buf_sz)
{
	cJSON *name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
	const char *n = (name && cJSON_IsString(name) && name->valuestring &&
			 name->valuestring[0])
				? name->valuestring
				: "(empty)";
	snprintf(buf, buf_sz, "#%03d  %s", index + 1, n);
	return buf;
}

static void clear_list_box(GtkListBox *box)
{
	GtkWidget *child;
	if (!box)
		return;
	while ((child = gtk_widget_get_first_child(GTK_WIDGET(box))) != NULL)
		gtk_list_box_remove(box, child);
}

static void append_index_row(GtkListBox *box, int index, const char *label)
{
	char line[96];
	GtkWidget *row, *lbl;

	if (label && label[0])
		snprintf(line, sizeof(line), "#%03d  %s", index + 1, label);
	else
		snprintf(line, sizeof(line), "#%03d  (empty)", index + 1);
	row = gtk_list_box_row_new();
	lbl = gtk_label_new(line);
	gtk_label_set_xalign(GTK_LABEL(lbl), 0);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), lbl);
	g_object_set_data(G_OBJECT(row), "roam-index", GINT_TO_POINTER(index));
	gtk_list_box_append(box, row);
}

static int row_roam_index(GtkListBoxRow *row)
{
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "roam-index"));
}

static int zone_members_contain(OptionalPage *page, int index)
{
	GtkWidget *child;

	if (!page->zone_members)
		return 0;
	child = gtk_widget_get_first_child(GTK_WIDGET(page->zone_members));
	while (child) {
		if (GTK_IS_LIST_BOX_ROW(child) &&
		    row_roam_index(GTK_LIST_BOX_ROW(child)) == index)
			return 1;
		child = gtk_widget_get_next_sibling(child);
	}
	return 0;
}

static int zone_member_count(OptionalPage *page)
{
	GtkWidget *child;
	int n = 0;

	if (!page->zone_members)
		return 0;
	child = gtk_widget_get_first_child(GTK_WIDGET(page->zone_members));
	while (child) {
		if (GTK_IS_LIST_BOX_ROW(child))
			n++;
		child = gtk_widget_get_next_sibling(child);
	}
	return n;
}

static const char *roam_channel_name(OptionalPage *page, int index, char *buf, size_t buf_sz)
{
	cJSON *arr, *item, *name;

	buf[0] = '\0';
	if (!page->root || index < 0)
		return buf;
	arr = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming channel");
	if (!arr || !cJSON_IsArray(arr))
		return buf;
	item = cJSON_GetArrayItem(arr, index);
	name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
	if (name && cJSON_IsString(name) && name->valuestring)
		snprintf(buf, buf_sz, "%s", name->valuestring);
	return buf;
}

static int roam_channel_bit_set(OptionalPage *page, int index)
{
	cJSON *bmp, *bit;
	char key[64];

	bmp = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming channel bitmap");
	if (!bmp || !cJSON_IsObject(bmp))
		return 0;
	snprintf(key, sizeof(key), "Roaming channel bit [%d]", index);
	bit = cJSON_GetObjectItemCaseSensitive(bmp, key);
	return bit && cJSON_IsNumber(bit) && bit->valuedouble != 0.0;
}

static void rebuild_zone_available(OptionalPage *page)
{
	cJSON *arr;
	int n;
	char namebuf[48];

	clear_list_box(page->zone_available);
	if (!page->root)
		return;
	arr = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming channel");
	if (!arr || !cJSON_IsArray(arr))
		return;
	n = cJSON_GetArraySize(arr);
	for (int i = 0; i < n; i++) {
		cJSON *item = cJSON_GetArrayItem(arr, i);
		cJSON *name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
		int named = name && cJSON_IsString(name) && name->valuestring &&
			    name->valuestring[0];
		if (zone_members_contain(page, i))
			continue;
		if (!named && !roam_channel_bit_set(page, i))
			continue;
		roam_channel_name(page, i, namebuf, sizeof(namebuf));
		append_index_row(page->zone_available, i, namebuf);
	}
}

static void on_zone_add(GtkButton *btn, gpointer data)
{
	OptionalPage *page = data;
	GtkListBoxRow *row;
	int idx;
	char namebuf[48];
	(void)btn;

	if (!page->zone_available || !page->zone_members)
		return;
	row = gtk_list_box_get_selected_row(page->zone_available);
	if (!row)
		return;
	idx = row_roam_index(row);
	if (zone_members_contain(page, idx))
		return;
	if (zone_member_count(page) >= page->zone_max_members) {
		cps_gtk_toast(page->st, "Roaming zone is full (64 members)");
		return;
	}
	roam_channel_name(page, idx, namebuf, sizeof(namebuf));
	append_index_row(page->zone_members, idx, namebuf);
	rebuild_zone_available(page);
}

static void on_zone_remove(GtkButton *btn, gpointer data)
{
	OptionalPage *page = data;
	GtkListBoxRow *row;
	(void)btn;

	if (!page->zone_members)
		return;
	row = gtk_list_box_get_selected_row(page->zone_members);
	if (!row)
		return;
	gtk_list_box_remove(page->zone_members, GTK_WIDGET(row));
	rebuild_zone_available(page);
}

static int count_zone_index_slots(cJSON *zone)
{
	int n = 0;
	char key[64];

	for (int i = 0; i < ROAM_ZONE_MAX_MEMBERS; i++) {
		snprintf(key, sizeof(key), "Roaming channel index [%d]", i);
		if (!cJSON_GetObjectItemCaseSensitive(zone, key))
			break;
		n++;
	}
	return n > 0 ? n : ROAM_ZONE_MAX_MEMBERS;
}

static void fill_roaming_zone_editor(OptionalPage *page, cJSON *zone, GtkWidget *host)
{
	GtkWidget *grid, *lists, *avail_box, *mem_box, *mid, *avail_scroll, *mem_scroll;
	GtkWidget *add_btn, *rem_btn;
	cJSON *name;
	char key[64];
	int maxm;

	page->is_roaming_zone = 1;
	maxm = count_zone_index_slots(zone);
	page->zone_max_members = maxm;

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_box_append(GTK_BOX(host), grid);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Name"), 0, 0, 1, 1);
	page->zone_name = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_max_length(page->zone_name, 16);
	gtk_widget_set_hexpand(GTK_WIDGET(page->zone_name), TRUE);
	name = cJSON_GetObjectItemCaseSensitive(zone, "Name");
	if (name && cJSON_IsString(name) && name->valuestring)
		gtk_editable_set_text(GTK_EDITABLE(page->zone_name), name->valuestring);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->zone_name), 1, 0, 1, 1);

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_widget_set_hexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(host), lists);

	avail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(avail_box, TRUE);
	gtk_widget_set_vexpand(avail_box, TRUE);
	gtk_box_append(GTK_BOX(avail_box), gtk_label_new("Available roaming channels"));
	avail_scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(avail_scroll, TRUE);
	gtk_widget_set_size_request(avail_scroll, 160, 180);
	page->zone_available = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(page->zone_available), "boxed-list");
	gtk_list_box_set_selection_mode(page->zone_available, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(avail_scroll),
				      GTK_WIDGET(page->zone_available));
	gtk_box_append(GTK_BOX(avail_box), avail_scroll);
	gtk_box_append(GTK_BOX(lists), avail_box);

	mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_valign(mid, GTK_ALIGN_CENTER);
	add_btn = gtk_button_new_with_label("Add →");
	rem_btn = gtk_button_new_with_label("← Remove");
	g_signal_connect(add_btn, "clicked", G_CALLBACK(on_zone_add), page);
	g_signal_connect(rem_btn, "clicked", G_CALLBACK(on_zone_remove), page);
	gtk_box_append(GTK_BOX(mid), add_btn);
	gtk_box_append(GTK_BOX(mid), rem_btn);
	gtk_box_append(GTK_BOX(lists), mid);

	mem_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_hexpand(mem_box, TRUE);
	gtk_widget_set_vexpand(mem_box, TRUE);
	gtk_box_append(GTK_BOX(mem_box), gtk_label_new("Zone members"));
	mem_scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(mem_scroll, TRUE);
	gtk_widget_set_size_request(mem_scroll, 160, 180);
	page->zone_members = GTK_LIST_BOX(gtk_list_box_new());
	gtk_widget_add_css_class(GTK_WIDGET(page->zone_members), "boxed-list");
	gtk_list_box_set_selection_mode(page->zone_members, GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(mem_scroll),
				      GTK_WIDGET(page->zone_members));
	gtk_box_append(GTK_BOX(mem_box), mem_scroll);
	gtk_box_append(GTK_BOX(lists), mem_box);

	for (int i = 0; i < maxm; i++) {
		cJSON *idx_field;
		int idx;
		char namebuf[48];

		snprintf(key, sizeof(key), "Roaming channel index [%d]", i);
		idx_field = cJSON_GetObjectItemCaseSensitive(zone, key);
		if (!idx_field || !cJSON_IsNumber(idx_field))
			continue;
		idx = (int)idx_field->valuedouble;
		if (idx < 0 || idx >= ROAM_UNUSED)
			continue;
		roam_channel_name(page, idx, namebuf, sizeof(namebuf));
		append_index_row(page->zone_members, idx, namebuf);
	}
	rebuild_zone_available(page);
}

static void apply_roaming_zone_to_object(OptionalPage *page, cJSON *zone)
{
	GtkWidget *child;
	const char *text;
	cJSON *name;
	char key[64];
	int slot = 0;
	int maxm = page->zone_max_members > 0 ? page->zone_max_members : ROAM_ZONE_MAX_MEMBERS;

	name = cJSON_GetObjectItemCaseSensitive(zone, "Name");
	if (name && cJSON_IsString(name) && page->zone_name) {
		text = gtk_editable_get_text(GTK_EDITABLE(page->zone_name));
		cJSON_SetValuestring(name, text ? text : "");
	}

	child = page->zone_members
			? gtk_widget_get_first_child(GTK_WIDGET(page->zone_members))
			: NULL;
	while (child && slot < maxm) {
		if (GTK_IS_LIST_BOX_ROW(child)) {
			int idx = row_roam_index(GTK_LIST_BOX_ROW(child));
			cJSON *field;

			snprintf(key, sizeof(key), "Roaming channel index [%d]", slot);
			field = cJSON_GetObjectItemCaseSensitive(zone, key);
			if (field && cJSON_IsNumber(field))
				cJSON_SetNumberValue(field, idx);
			slot++;
		}
		child = gtk_widget_get_next_sibling(child);
	}
	for (; slot < maxm; slot++) {
		cJSON *field;
		snprintf(key, sizeof(key), "Roaming channel index [%d]", slot);
		field = cJSON_GetObjectItemCaseSensitive(zone, key);
		if (field && cJSON_IsNumber(field))
			cJSON_SetNumberValue(field, ROAM_UNUSED);
	}
}

static void show_bank_item(OptionalPage *page, cJSON *arr, int index)
{
	GtkWidget *child;
	cJSON *item;
	guint sel;
	const char *section_name = NULL;

	if (!page->bank_detail)
		return;

	while ((child = gtk_widget_get_first_child(page->bank_detail)) != NULL)
		gtk_box_remove(GTK_BOX(page->bank_detail), child);
	free_field_editors(page);

	page->bank_index = index;
	item = cJSON_GetArrayItem(arr, index);
	if (!item || !cJSON_IsObject(item)) {
		gtk_box_append(GTK_BOX(page->bank_detail),
			       gtk_label_new("Select a bank slot to edit."));
		return;
	}

	sel = gtk_drop_down_get_selected(page->section);
	if (sel < (guint)page->nsections)
		section_name = page->section_names[sel];
	if (section_name && g_ascii_strcasecmp(section_name, "Roaming zone") == 0)
		fill_roaming_zone_editor(page, item, page->bank_detail);
	else
		fill_object_editors(page, item, page->bank_detail);
}

static void on_bank_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
	OptionalPage *page = data;
	guint sel;
	cJSON *section;
	int index;
	(void)box;

	if (!page || !row || !page->root || page->nsections == 0)
		return;
	sel = gtk_drop_down_get_selected(page->section);
	if (sel >= (guint)page->nsections)
		return;
	section = cJSON_GetObjectItemCaseSensitive(page->root, page->section_names[sel]);
	if (!section || !cJSON_IsArray(section))
		return;
	index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "bank-index"));
	show_bank_item(page, section, index);
}

static void rebuild_bank_section(OptionalPage *page, cJSON *arr)
{
	GtkWidget *paned, *scroller;
	int n = cJSON_GetArraySize(arr);
	int prefer = -1;

	page->is_bank = 1;
	paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_widget_set_hexpand(paned, TRUE);
	gtk_widget_set_vexpand(paned, TRUE);
	gtk_paned_set_wide_handle(GTK_PANED(paned), TRUE);
	gtk_box_append(GTK_BOX(page->fields_host), paned);

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_size_request(scroller, 220, -1);
	gtk_widget_set_vexpand(scroller, TRUE);
	page->bank_list = GTK_LIST_BOX(gtk_list_box_new());
	gtk_list_box_set_selection_mode(page->bank_list, GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(GTK_WIDGET(page->bank_list), "boxed-list");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller),
				      GTK_WIDGET(page->bank_list));
	gtk_paned_set_start_child(GTK_PANED(paned), scroller);

	page->bank_detail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_hexpand(page->bank_detail, TRUE);
	gtk_widget_set_vexpand(page->bank_detail, TRUE);
	gtk_paned_set_end_child(GTK_PANED(paned), page->bank_detail);

	for (int i = 0; i < n; i++) {
		cJSON *item = cJSON_GetArrayItem(arr, i);
		char line[80];
		GtkWidget *row, *label;
		cJSON *name;

		bank_item_label(item, i, line, sizeof(line));
		row = gtk_list_box_row_new();
		label = gtk_label_new(line);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		g_object_set_data(G_OBJECT(row), "bank-index", GINT_TO_POINTER(i));
		gtk_list_box_append(page->bank_list, row);

		name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
		if (prefer < 0 && name && cJSON_IsString(name) && name->valuestring &&
		    name->valuestring[0])
			prefer = i;
	}

	g_signal_connect(page->bank_list, "row-selected", G_CALLBACK(on_bank_row_selected),
			 page);

	if (n == 0) {
		gtk_box_append(GTK_BOX(page->bank_detail), gtk_label_new("Empty bank."));
	} else {
		int pick = prefer >= 0 ? prefer : 0;
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(page->bank_list, pick);
		if (row)
			gtk_list_box_select_row(page->bank_list, row);
		else
			gtk_box_append(GTK_BOX(page->bank_detail),
				       gtk_label_new("Select a bank slot to edit."));
	}
}

static void rebuild_section_fields(OptionalPage *page)
{
	guint sel;
	cJSON *section;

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
		rebuild_bank_section(page, section);
		return;
	}
	if (!cJSON_IsObject(section)) {
		gtk_box_append(GTK_BOX(page->fields_host),
			       gtk_label_new("Unsupported section type."));
		return;
	}

	/* Huge bitmaps are unwieldy as flat grids — hint instead. */
	{
		int nfields = 0;
		for (cJSON *it = section->child; it; it = it->next)
			nfields++;
		if (nfields > 80) {
			char msg[160];
			snprintf(msg, sizeof(msg),
				 "This section has %d fields (bitmap/bank flags). "
				 "Edit roaming channels/zones in their bank sections; "
				 "bits are set automatically on Apply.",
				 nfields);
			gtk_box_append(GTK_BOX(page->fields_host), gtk_label_new(msg));
			return;
		}
	}

	fill_object_editors(page, section, page->fields_host);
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
	if (!section) {
		cps_gtk_toast(st, "Section missing");
		return;
	}

	if (cJSON_IsArray(section)) {
		cJSON *item;
		if (page->bank_index < 0) {
			cps_gtk_toast(st, "Select a bank slot to edit");
			return;
		}
		item = cJSON_GetArrayItem(section, page->bank_index);
		if (!item || !cJSON_IsObject(item)) {
			cps_gtk_toast(st, "Invalid bank slot");
			return;
		}
		if (page->is_roaming_zone) {
			apply_roaming_zone_to_object(page, item);
		} else {
			if (page->nfields == 0) {
				cps_gtk_toast(st, "Select a bank slot to edit");
				return;
			}
			apply_fields_to_object(page, item);
		}
		sync_roaming_bitmap(page, page->section_names[sel], page->bank_index);
		if (page->bank_list) {
			GtkListBoxRow *row =
				gtk_list_box_get_row_at_index(page->bank_list, page->bank_index);
			if (row) {
				char line[80];
				GtkWidget *label = gtk_list_box_row_get_child(row);
				bank_item_label(item, page->bank_index, line, sizeof(line));
				if (GTK_IS_LABEL(label))
					gtk_label_set_text(GTK_LABEL(label), line);
			}
		}
	} else if (cJSON_IsObject(section)) {
		if (page->nfields == 0) {
			cps_gtk_toast(st, "This section cannot be edited here");
			return;
		}
		apply_fields_to_object(page, section);
	} else {
		cps_gtk_toast(st, "This section cannot be edited here");
		return;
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
			       gtk_label_new(
				       "Radio settings (APRS/GPS/Boot/…) need an AnyTone codeplug."));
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
	page->bank_index = -1;
	g_object_set_data_full(G_OBJECT(st->optional_host), "optional-page", page,
			       free_optional_page);

	for (cJSON *it = root->child; it; it = it->next) {
		if (it->string && strncmp(it->string, "__", 2) != 0)
			n++;
	}
	page->nsections = n;
	page->section_names = g_new0(char *, (gsize)(n > 0 ? n : 1));
	n = 0;
	for (cJSON *it = root->child; it; it = it->next) {
		if (!it->string || strncmp(it->string, "__", 2) == 0)
			continue;
		page->section_names[n++] = g_strdup(it->string);
	}
	page->nsections = n;
	if (n > 1)
		qsort(page->section_names, (size_t)n, sizeof(char *), cmp_sections);

	hint = gtk_label_new(
		"AnyTone radio settings (General, Boot, APRS, GPS, roaming, …). "
		"Bank sections use a slot list plus Apply. Roaming zones use a dual-list "
		"of roaming channels; bitmaps update on Apply.");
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
