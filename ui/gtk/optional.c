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
	/* GPS roaming zone geofence editor */
	int is_gps_roaming_zone;
	GtkDropDown *gps_enable;
	GtkDropDown *gps_roam_zone;
	int *gps_zone_indices; /* parallel to gps_roam_zone choices */
	int gps_zone_n;
	GtkEntry *gps_lat_deg;
	GtkEntry *gps_lat_min;
	GtkEntry *gps_lat_centi;
	GtkDropDown *gps_lat_hemi;
	GtkEntry *gps_lon_deg;
	GtkEntry *gps_lon_min;
	GtkEntry *gps_lon_centi;
	GtkDropDown *gps_lon_hemi;
	GtkEntry *gps_radius;
	GtkLabel *gps_summary;
} OptionalPage;

static const char *json_str_field(cJSON *obj, const char *key, const char *fallback);
static void set_json_string(cJSON *obj, const char *key, const char *value);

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
	page->is_gps_roaming_zone = 0;
	page->gps_enable = NULL;
	page->gps_roam_zone = NULL;
	g_free(page->gps_zone_indices);
	page->gps_zone_indices = NULL;
	page->gps_zone_n = 0;
	page->gps_lat_deg = NULL;
	page->gps_lat_min = NULL;
	page->gps_lat_centi = NULL;
	page->gps_lat_hemi = NULL;
	page->gps_lon_deg = NULL;
	page->gps_lon_min = NULL;
	page->gps_lon_centi = NULL;
	page->gps_lon_hemi = NULL;
	page->gps_radius = NULL;
	page->gps_summary = NULL;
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

#define APRS_PATH_KEY "__aprs_path__"
#define APRS_PATH_A "APRS path string 0-14h"
#define APRS_PATH_B "APRS path 15h-38h"
#define APRS_PATH_A_LEN 24
#define APRS_PATH_B_LEN 35

static int field_is_frequency(const char *name)
{
	return name && (strstr(name, "requency") != NULL || strstr(name, "Frequency") != NULL);
}

static int field_is_aprs_symbol(const char *name)
{
	return name && (strcmp(name, "APRS symbol") == 0 ||
			strcmp(name, "APRS symbol table") == 0);
}

static int field_is_aprs_path_half(const char *name)
{
	return name && (strcmp(name, APRS_PATH_A) == 0 || strcmp(name, APRS_PATH_B) == 0);
}

static const char *aprs_field_group(const char *name)
{
	if (!name)
		return "General";
	if (g_str_has_prefix(name, "FM APRS") || strstr(name, "FM APRS"))
		return "FM APRS";
	if (g_str_has_prefix(name, "DMR") || g_str_has_prefix(name, "Channel index") ||
	    g_str_has_prefix(name, "Timeslot") || g_str_has_prefix(name, "Call type"))
		return "DMR APRS";
	if (field_is_aprs_path_half(name) || field_is_aprs_symbol(name) ||
	    g_str_has_prefix(name, "Destination") || g_str_has_prefix(name, "Source") ||
	    strcmp(name, APRS_PATH_KEY) == 0)
		return "Path and symbol";
	if (strstr(name, "atitude") || strstr(name, "ongitude") ||
	    strstr(name, "altitude") || strstr(name, "Fixed location") ||
	    strstr(name, "Position"))
		return "Position";
	return "General";
}

static int section_wants_aprs_groups(const char *section)
{
	return section && g_ascii_strcasecmp(section, "APRS settings") == 0;
}

static GtkWidget *make_field_editor(OptionalPage *page, cJSON *it, cJSON *enums,
				    cJSON *units, char *labuf, size_t labuf_sz)
{
	GtkWidget *editor;
	char buf[64];
	cJSON *choices = NULL;
	cJSON *unit = NULL;
	int mhz = 0;
	int symbol = 0;

	if (units && cJSON_IsObject(units))
		unit = cJSON_GetObjectItemCaseSensitive(units, it->string);

	if (field_is_frequency(it->string) && cJSON_IsNumber(it)) {
		mhz = 1;
		snprintf(labuf, labuf_sz, "%s (MHz)", it->string);
	} else if (field_is_aprs_symbol(it->string) && cJSON_IsNumber(it)) {
		symbol = 1;
		snprintf(labuf, labuf_sz, "%s (char)", it->string);
	} else if (unit && cJSON_IsString(unit) && unit->valuestring && unit->valuestring[0]) {
		snprintf(labuf, labuf_sz, "%s (%s)", it->string, unit->valuestring);
	} else {
		snprintf(labuf, labuf_sz, "%s", it->string);
	}

	if (enums) {
		choices = cJSON_GetObjectItemCaseSensitive(enums, it->string);
		if (choices && !cJSON_IsArray(choices))
			choices = NULL;
	}

	if (choices && cJSON_IsArray(choices) && cJSON_IsString(it)) {
		editor = enum_dropdown_from_choices(choices,
						    it->valuestring ? it->valuestring : "");
		if (!editor) {
			editor = gtk_entry_new();
			gtk_editable_set_text(GTK_EDITABLE(editor),
					      it->valuestring ? it->valuestring : "");
		}
	} else if (cJSON_IsBool(it)) {
		editor = gtk_drop_down_new_from_strings((const char *[]){ "No", "Yes", NULL });
		gtk_drop_down_set_selected(GTK_DROP_DOWN(editor), cJSON_IsTrue(it) ? 1 : 0);
	} else if (mhz) {
		editor = gtk_entry_new();
		snprintf(buf, sizeof(buf), "%.5f", it->valuedouble / 100000.0);
		gtk_editable_set_text(GTK_EDITABLE(editor), buf);
		g_object_set_data(G_OBJECT(editor), "cps-mhz", GINT_TO_POINTER(1));
	} else if (symbol) {
		editor = gtk_entry_new();
		gtk_entry_set_max_length(GTK_ENTRY(editor), 1);
		if ((int)it->valuedouble >= 32 && (int)it->valuedouble < 127) {
			buf[0] = (char)(int)it->valuedouble;
			buf[1] = '\0';
		} else {
			buf[0] = '\0';
		}
		gtk_editable_set_text(GTK_EDITABLE(editor), buf);
		g_object_set_data(G_OBJECT(editor), "cps-symbol", GINT_TO_POINTER(1));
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

	(void)page;
	return editor;
}

static void append_editor_row(OptionalPage *page, GtkWidget *grid, int grid_row,
			      const char *labuf, const char *key, GtkWidget *editor)
{
	GtkWidget *label = gtk_label_new(labuf);
	gtk_widget_set_halign(label, GTK_ALIGN_END);
	gtk_label_set_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_xalign(GTK_LABEL(label), 1.0f);
	gtk_widget_set_size_request(label, 140, -1);
	gtk_grid_attach(GTK_GRID(grid), label, 0, grid_row, 1, 1);
	gtk_widget_set_hexpand(editor, TRUE);
	gtk_grid_attach(GTK_GRID(grid), editor, 1, grid_row, 1, 1);
	page->field_keys[page->nfields] = (char *)key;
	page->field_widgets[page->nfields] = editor;
	page->nfields++;
}

static void fill_object_editors(OptionalPage *page, cJSON *obj, GtkWidget *host)
{
	cJSON *enums;
	cJSON *units = NULL;
	const char *section = current_section_name(page);
	int aprs_groups = section_wants_aprs_groups(section);
	int has_path_a = 0, has_path_b = 0;
	int cap = 0;
	static const char *aprs_groups_order[] = {
		"General", "FM APRS", "DMR APRS", "Path and symbol", "Position", NULL
	};

	enums = section_enum_choices(page, section);
	if (enums)
		units = cJSON_GetObjectItemCaseSensitive(enums, "__units__");
	for (cJSON *it = obj->child; it; it = it->next) {
		if (!it->string || strncmp(it->string, "__", 2) == 0)
			continue;
		if (strcmp(it->string, APRS_PATH_A) == 0)
			has_path_a = 1;
		if (strcmp(it->string, APRS_PATH_B) == 0)
			has_path_b = 1;
		cap++;
	}
	if (has_path_a && has_path_b)
		cap++; /* combined path editor */
	page->field_keys = g_new0(char *, (gsize)(cap > 0 ? cap : 1));
	page->field_widgets = g_new0(GtkWidget *, (gsize)(cap > 0 ? cap : 1));

	if (!aprs_groups) {
		GtkWidget *cols = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 28);
		GtkWidget *left = gtk_grid_new();
		GtkWidget *right = gtk_grid_new();
		int n = 0;

		gtk_widget_set_hexpand(cols, TRUE);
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
			GtkWidget *grid, *editor;
			char labuf[96];
			int grid_row;

			if (!it->string || strncmp(it->string, "__", 2) == 0)
				continue;
			if (field_is_aprs_path_half(it->string) && has_path_a && has_path_b)
				continue;

			grid = (n % 2 == 0) ? left : right;
			grid_row = n / 2;
			editor = make_field_editor(page, it, enums, units, labuf, sizeof(labuf));
			append_editor_row(page, grid, grid_row, labuf, it->string, editor);
			n++;
		}

		if (has_path_a && has_path_b) {
			GtkWidget *grid = (n % 2 == 0) ? left : right;
			GtkWidget *editor = gtk_entry_new();
			char path[APRS_PATH_A_LEN + APRS_PATH_B_LEN + 1];
			const char *a = json_str_field(obj, APRS_PATH_A, "");
			const char *b = json_str_field(obj, APRS_PATH_B, "");
			snprintf(path, sizeof(path), "%s%s", a ? a : "", b ? b : "");
			gtk_editable_set_text(GTK_EDITABLE(editor), path);
			append_editor_row(page, grid, n / 2, "APRS path", APRS_PATH_KEY, editor);
		}
	} else {
		for (int g = 0; aprs_groups_order[g]; g++) {
			const char *gname = aprs_groups_order[g];
			GtkWidget *hdr, *cols, *left, *right;
			int n = 0;
			int any = 0;

			for (cJSON *it = obj->child; it; it = it->next) {
				if (!it->string || strncmp(it->string, "__", 2) == 0)
					continue;
				if (field_is_aprs_path_half(it->string) && has_path_a &&
				    has_path_b) {
					if (strcmp(gname, "Path and symbol") == 0)
						any = 1;
					continue;
				}
				if (strcmp(aprs_field_group(it->string), gname) == 0)
					any = 1;
			}
			if (!any)
				continue;

			hdr = gtk_label_new(gname);
			gtk_widget_add_css_class(hdr, "heading");
			gtk_widget_set_halign(hdr, GTK_ALIGN_START);
			gtk_widget_set_margin_top(hdr, page->nfields ? 12 : 0);
			gtk_box_append(GTK_BOX(host), hdr);

			cols = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 28);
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

			if (strcmp(gname, "Path and symbol") == 0 && has_path_a && has_path_b) {
				GtkWidget *editor = gtk_entry_new();
				char path[APRS_PATH_A_LEN + APRS_PATH_B_LEN + 1];
				const char *a = json_str_field(obj, APRS_PATH_A, "");
				const char *b = json_str_field(obj, APRS_PATH_B, "");
				snprintf(path, sizeof(path), "%s%s", a ? a : "", b ? b : "");
				gtk_editable_set_text(GTK_EDITABLE(editor), path);
				append_editor_row(page, left, 0, "APRS path", APRS_PATH_KEY,
						  editor);
				n = 1;
			}

			for (cJSON *it = obj->child; it; it = it->next) {
				GtkWidget *grid, *editor;
				char labuf[96];

				if (!it->string || strncmp(it->string, "__", 2) == 0)
					continue;
				if (field_is_aprs_path_half(it->string))
					continue;
				if (strcmp(aprs_field_group(it->string), gname) != 0)
					continue;

				grid = (n % 2 == 0) ? left : right;
				editor = make_field_editor(page, it, enums, units, labuf,
							   sizeof(labuf));
				append_editor_row(page, grid, n / 2, labuf, it->string, editor);
				n++;
			}
		}
	}

	if (page->nfields == 0)
		gtk_box_append(GTK_BOX(host),
			       gtk_label_new("No editable fields in this item."));
}

static void apply_fields_to_object(OptionalPage *page, cJSON *obj)
{
	for (int i = 0; i < page->nfields; i++) {
		const char *key = page->field_keys[i];
		GtkWidget *w = page->field_widgets[i];
		cJSON *old;
		const char *text;

		if (!key || !w)
			continue;

		if (strcmp(key, APRS_PATH_KEY) == 0) {
			char a[APRS_PATH_A_LEN + 1];
			char b[APRS_PATH_B_LEN + 1];
			size_t len;

			text = gtk_editable_get_text(GTK_EDITABLE(w));
			if (!text)
				text = "";
			len = strlen(text);
			memset(a, 0, sizeof(a));
			memset(b, 0, sizeof(b));
			memcpy(a, text, len > APRS_PATH_A_LEN ? APRS_PATH_A_LEN : len);
			if (len > APRS_PATH_A_LEN) {
				size_t rest = len - APRS_PATH_A_LEN;
				if (rest > APRS_PATH_B_LEN)
					rest = APRS_PATH_B_LEN;
				memcpy(b, text + APRS_PATH_A_LEN, rest);
			}
			set_json_string(obj, APRS_PATH_A, a);
			set_json_string(obj, APRS_PATH_B, b);
			continue;
		}

		old = cJSON_GetObjectItemCaseSensitive(obj, key);
		if (!old)
			continue;
		if (GTK_IS_DROP_DOWN(w) && cJSON_IsBool(old)) {
			cJSON_SetBoolValue(old,
					   gtk_drop_down_get_selected(GTK_DROP_DOWN(w)) ? 1
											: 0);
		} else if (GTK_IS_DROP_DOWN(w) && cJSON_IsString(old)) {
			GtkStringObject *so = gtk_drop_down_get_selected_item(GTK_DROP_DOWN(w));
			const char *label = so ? gtk_string_object_get_string(so) : NULL;
			cJSON_SetValuestring(old, label ? label : "");
		} else if (GTK_IS_EDITABLE(w) && cJSON_IsNumber(old) &&
			   g_object_get_data(G_OBJECT(w), "cps-mhz")) {
			double mhz = 0;
			text = gtk_editable_get_text(GTK_EDITABLE(w));
			if (sscanf(text, "%lf", &mhz) == 1)
				cJSON_SetNumberValue(old, mhz * 100000.0);
		} else if (GTK_IS_EDITABLE(w) && cJSON_IsNumber(old) &&
			   g_object_get_data(G_OBJECT(w), "cps-symbol")) {
			text = gtk_editable_get_text(GTK_EDITABLE(w));
			cJSON_SetNumberValue(old, (text && text[0]) ? (double)(unsigned char)text[0]
								   : 0.0);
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

static int json_int_field(cJSON *obj, const char *key, int fallback)
{
	cJSON *v = obj ? cJSON_GetObjectItemCaseSensitive(obj, key) : NULL;
	if (v && (cJSON_IsNumber(v) || cJSON_IsBool(v)))
		return (int)v->valuedouble;
	return fallback;
}

static const char *json_str_field(cJSON *obj, const char *key, const char *fallback)
{
	cJSON *v = obj ? cJSON_GetObjectItemCaseSensitive(obj, key) : NULL;
	if (v && cJSON_IsString(v) && v->valuestring)
		return v->valuestring;
	return fallback;
}

static int json_freq_nonzero(cJSON *obj, const char *key)
{
	cJSON *v = obj ? cJSON_GetObjectItemCaseSensitive(obj, key) : NULL;
	return v && cJSON_IsNumber(v) && v->valuedouble != 0.0;
}

static int roaming_channel_occupied(cJSON *item)
{
	const char *name;

	if (!item || !cJSON_IsObject(item))
		return 0;
	name = json_str_field(item, "Name", "");
	if (name && name[0])
		return 1;
	if (json_freq_nonzero(item, "RX frequency") || json_freq_nonzero(item, "TX frequency"))
		return 1;
	return 0;
}

static int roaming_zone_occupied(cJSON *item)
{
	const char *name;

	if (!item || !cJSON_IsObject(item))
		return 0;
	name = json_str_field(item, "Name", "");
	if (name && name[0])
		return 1;
	for (cJSON *it = item->child; it; it = it->next) {
		if (!it->string || !strstr(it->string, "channel index"))
			continue;
		if (cJSON_IsNumber(it) && (int)it->valuedouble != ROAM_UNUSED)
			return 1;
	}
	return 0;
}

static void sync_roaming_bitmap(OptionalPage *page, const char *section_name, int index)
{
	cJSON *bmp = NULL;
	cJSON *section;
	cJSON *item;
	char key[64];
	cJSON *bit;
	int occupied = 0;

	if (!page->root || index < 0)
		return;
	section = cJSON_GetObjectItemCaseSensitive(page->root, section_name);
	item = (section && cJSON_IsArray(section)) ? cJSON_GetArrayItem(section, index)
						   : NULL;
	if (g_ascii_strcasecmp(section_name, "Roaming channel") == 0) {
		bmp = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming channel bitmap");
		snprintf(key, sizeof(key), "Roaming channel bit [%d]", index);
		occupied = roaming_channel_occupied(item);
	} else if (g_ascii_strcasecmp(section_name, "Roaming zone") == 0) {
		bmp = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming zone bitmap");
		snprintf(key, sizeof(key), "Roaming zone enable bit [%d]", index);
		occupied = roaming_zone_occupied(item);
	} else {
		return;
	}
	if (!bmp || !cJSON_IsObject(bmp))
		return;
	bit = cJSON_GetObjectItemCaseSensitive(bmp, key);
	if (bit && cJSON_IsNumber(bit))
		cJSON_SetNumberValue(bit, occupied ? 1 : 0);
}

static void set_json_number(cJSON *obj, const char *key, double value)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
	if (v && cJSON_IsNumber(v))
		cJSON_SetNumberValue(v, value);
	else if (v && cJSON_IsBool(v))
		cJSON_SetBoolValue(v, value != 0.0);
	else if (!v)
		cJSON_AddNumberToObject(obj, key, value);
}

static void set_json_string(cJSON *obj, const char *key, const char *value)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
	if (v && cJSON_IsString(v))
		cJSON_SetValuestring(v, value ? value : "");
	else if (!v)
		cJSON_AddStringToObject(obj, key, value ? value : "");
}

static double dms_to_decimal(int deg, int min, int centi, int south_or_west)
{
	double v = (double)deg + ((double)min + (double)centi / 100.0) / 60.0;
	return south_or_west ? -v : v;
}

static void format_gps_zone_summary(cJSON *item, char *buf, size_t buf_sz)
{
	int en;
	int zidx;
	int lat_s, lon_w;
	double lat, lon;
	int radius;
	const char *hemi_lat, *hemi_lon;

	if (!item) {
		snprintf(buf, buf_sz, "(empty)");
		return;
	}
	hemi_lat = json_str_field(item, "Latitude hemisphere", "North");
	hemi_lon = json_str_field(item, "Longitude hemisphere", "East");
	lat_s = (g_ascii_strcasecmp(hemi_lat, "South") == 0);
	lon_w = (g_ascii_strcasecmp(hemi_lon, "West") == 0);
	lat = dms_to_decimal(json_int_field(item, "Latitude degree", 0),
			     json_int_field(item, "Latitude minutes", 0),
			     json_int_field(item, "Latitude centi-minute", 0), lat_s);
	lon = dms_to_decimal(json_int_field(item, "Longitude degrees", 0),
			     json_int_field(item, "Longitude minutes", 0),
			     json_int_field(item, "Longitude centi-minutes", 0), lon_w);
	radius = json_int_field(item, "Radius", 0);
	zidx = json_int_field(item, "Roaming zone index", ROAM_UNUSED);
	{
		const char *en_s = json_str_field(item, "Zone enable", NULL);
		if (en_s)
			en = (g_ascii_strcasecmp(en_s, "On") == 0);
		else
			en = json_int_field(item, "Zone enable", 0);
	}
	if (!en && zidx == ROAM_UNUSED && lat == 0.0 && lon == 0.0 && radius == 0) {
		snprintf(buf, buf_sz, "(empty)");
		return;
	}
	if (zidx == ROAM_UNUSED)
		snprintf(buf, buf_sz, "%s %.3f,%.3f r=%d", en ? "On" : "Off", lat, lon,
			 radius);
	else
		snprintf(buf, buf_sz, "%s %.3f,%.3f r=%d z#%03d", en ? "On" : "Off", lat,
			 lon, radius, zidx + 1);
}

static const char *bank_item_label(cJSON *item, int index, char *buf, size_t buf_sz)
{
	cJSON *name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
	const char *n;

	if (item && cJSON_GetObjectItemCaseSensitive(item, "Latitude degree") &&
	    cJSON_GetObjectItemCaseSensitive(item, "Roaming zone index")) {
		char sum[64];
		format_gps_zone_summary(item, sum, sizeof(sum));
		snprintf(buf, buf_sz, "#%03d  %s", index + 1, sum);
		return buf;
	}

	if (item && cJSON_GetObjectItemCaseSensitive(item, "SSID") &&
	    cJSON_GetObjectItemCaseSensitive(item, "Call")) {
		const char *call = json_str_field(item, "Call", "");
		int ssid = json_int_field(item, "SSID", 16);
		const char *en = json_str_field(item, "Enable filter", NULL);
		int on = en ? (g_ascii_strcasecmp(en, "On") == 0)
			    : json_int_field(item, "Enable filter", 0);
		if ((!call || !call[0]) && ssid >= 16) {
			snprintf(buf, buf_sz, "#%03d  (empty)", index + 1);
		} else if (ssid >= 16) {
			snprintf(buf, buf_sz, "#%03d  %s%s", index + 1,
				 call && call[0] ? call : "?", on ? "" : " (off)");
		} else {
			snprintf(buf, buf_sz, "#%03d  %s-%d%s", index + 1,
				 call && call[0] ? call : "?", ssid, on ? "" : " (off)");
		}
		return buf;
	}

	if (item && cJSON_GetObjectItemCaseSensitive(item, "RX frequency")) {
		cJSON *rx = cJSON_GetObjectItemCaseSensitive(item, "RX frequency");
		n = (name && cJSON_IsString(name) && name->valuestring && name->valuestring[0])
			    ? name->valuestring
			    : NULL;
		if (rx && cJSON_IsNumber(rx) && rx->valuedouble != 0.0) {
			double mhz = rx->valuedouble / 100000.0;
			if (n)
				snprintf(buf, buf_sz, "#%03d  %s  %.4f", index + 1, n, mhz);
			else
				snprintf(buf, buf_sz, "#%03d  %.4f MHz", index + 1, mhz);
		} else {
			snprintf(buf, buf_sz, "#%03d  %s", index + 1, n ? n : "(empty)");
		}
		return buf;
	}

	n = (name && cJSON_IsString(name) && name->valuestring && name->valuestring[0])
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
	gtk_widget_set_hexpand(avail_scroll, TRUE);
	gtk_widget_set_vexpand(avail_scroll, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(avail_scroll),
							FALSE);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(avail_scroll),
							 FALSE);
	gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(avail_scroll), 140);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(avail_scroll), 120);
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
	gtk_widget_set_hexpand(mem_scroll, TRUE);
	gtk_widget_set_vexpand(mem_scroll, TRUE);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(mem_scroll),
							FALSE);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(mem_scroll),
							 FALSE);
	gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(mem_scroll), 140);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(mem_scroll), 120);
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

static GtkEntry *attach_num_entry(GtkGrid *grid, int row, int col, int value, int max_len)
{
	GtkWidget *entry;
	char buf[16];

	entry = gtk_entry_new();
	gtk_entry_set_input_purpose(GTK_ENTRY(entry), GTK_INPUT_PURPOSE_DIGITS);
	gtk_entry_set_max_length(GTK_ENTRY(entry), max_len);
	snprintf(buf, sizeof(buf), "%d", value);
	gtk_editable_set_text(GTK_EDITABLE(entry), buf);
	gtk_widget_set_hexpand(entry, TRUE);
	gtk_grid_attach(grid, entry, col, row, 1, 1);
	return GTK_ENTRY(entry);
}

static int entry_int(GtkEntry *entry, int fallback)
{
	const char *text;
	int v;

	if (!entry)
		return fallback;
	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (!text || sscanf(text, "%d", &v) != 1)
		return fallback;
	return v;
}

static void update_gps_summary(OptionalPage *page)
{
	char buf[128];
	int lat_s, lon_w;
	double lat, lon;
	int radius, zsel, zidx;
	const char *en;

	if (!page->gps_summary)
		return;
	lat_s = page->gps_lat_hemi &&
		gtk_drop_down_get_selected(page->gps_lat_hemi) == 1;
	lon_w = page->gps_lon_hemi &&
		gtk_drop_down_get_selected(page->gps_lon_hemi) == 1;
	lat = dms_to_decimal(entry_int(page->gps_lat_deg, 0),
			     entry_int(page->gps_lat_min, 0),
			     entry_int(page->gps_lat_centi, 0), lat_s);
	lon = dms_to_decimal(entry_int(page->gps_lon_deg, 0),
			     entry_int(page->gps_lon_min, 0),
			     entry_int(page->gps_lon_centi, 0), lon_w);
	radius = entry_int(page->gps_radius, 0);
	en = (page->gps_enable && gtk_drop_down_get_selected(page->gps_enable) == 1)
		     ? "On"
		     : "Off";
	zsel = page->gps_roam_zone ? (int)gtk_drop_down_get_selected(page->gps_roam_zone)
				   : 0;
	zidx = (zsel >= 0 && zsel < page->gps_zone_n) ? page->gps_zone_indices[zsel]
						      : ROAM_UNUSED;
	if (zidx == ROAM_UNUSED)
		snprintf(buf, sizeof(buf), "Preview: %s  %.5f, %.5f  radius %d  (no zone)",
			 en, lat, lon, radius);
	else
		snprintf(buf, sizeof(buf),
			 "Preview: %s  %.5f, %.5f  radius %d  → roaming zone #%03d", en,
			 lat, lon, radius, zidx + 1);
	gtk_label_set_text(page->gps_summary, buf);
}

static void on_gps_field_changed(GtkEditable *editable, gpointer data)
{
	(void)editable;
	update_gps_summary(data);
}

static void on_gps_dropdown_changed(GtkDropDown *dd, GParamSpec *pspec, gpointer data)
{
	(void)dd;
	(void)pspec;
	update_gps_summary(data);
}

static const char *roam_zone_name(OptionalPage *page, int index, char *buf, size_t buf_sz)
{
	cJSON *arr, *item, *name;

	buf[0] = '\0';
	if (!page->root || index < 0)
		return buf;
	arr = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming zone");
	if (!arr || !cJSON_IsArray(arr))
		return buf;
	item = cJSON_GetArrayItem(arr, index);
	name = item ? cJSON_GetObjectItemCaseSensitive(item, "Name") : NULL;
	if (name && cJSON_IsString(name) && name->valuestring)
		snprintf(buf, buf_sz, "%s", name->valuestring);
	return buf;
}

static void fill_gps_roaming_zone_editor(OptionalPage *page, cJSON *zone, GtkWidget *host)
{
	GtkWidget *grid, *label;
	cJSON *zones;
	const char **zone_labels;
	int nzones = 0;
	int cur_zone;
	int sel_zone = 0;
	int i;
	const char *en_s;
	const char *lat_h;
	const char *lon_h;

	page->is_gps_roaming_zone = 1;

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_box_append(GTK_BOX(host), grid);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Enable"), 0, 0, 1, 1);
	page->gps_enable = GTK_DROP_DOWN(
		gtk_drop_down_new_from_strings((const char *[]){ "Off", "On", NULL }));
	en_s = json_str_field(zone, "Zone enable", NULL);
	if (en_s)
		gtk_drop_down_set_selected(page->gps_enable,
					   g_ascii_strcasecmp(en_s, "On") == 0 ? 1 : 0);
	else
		gtk_drop_down_set_selected(page->gps_enable,
					   json_int_field(zone, "Zone enable", 0) ? 1 : 0);
	g_signal_connect(page->gps_enable, "notify::selected",
			 G_CALLBACK(on_gps_dropdown_changed), page);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->gps_enable), 1, 0, 4, 1);

	zones = cJSON_GetObjectItemCaseSensitive(page->root, "Roaming zone");
	if (zones && cJSON_IsArray(zones))
		nzones = cJSON_GetArraySize(zones);
	page->gps_zone_n = nzones + 1;
	page->gps_zone_indices = g_new0(int, (gsize)page->gps_zone_n);
	zone_labels = g_new0(const char *, (gsize)page->gps_zone_n + 1);
	page->gps_zone_indices[0] = ROAM_UNUSED;
	zone_labels[0] = g_strdup("Disabled (0xff)");
	cur_zone = json_int_field(zone, "Roaming zone index", ROAM_UNUSED);
	for (i = 0; i < nzones; i++) {
		char namebuf[48];
		char *line;

		roam_zone_name(page, i, namebuf, sizeof(namebuf));
		line = g_strdup_printf("#%03d  %s", i + 1,
				       namebuf[0] ? namebuf : "(unnamed)");
		page->gps_zone_indices[i + 1] = i;
		zone_labels[i + 1] = line;
		if (i == cur_zone)
			sel_zone = i + 1;
	}
	zone_labels[page->gps_zone_n] = NULL;
	page->gps_roam_zone = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(zone_labels));
	gtk_drop_down_set_selected(page->gps_roam_zone, (guint)sel_zone);
	g_signal_connect(page->gps_roam_zone, "notify::selected",
			 G_CALLBACK(on_gps_dropdown_changed), page);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Roaming zone"), 0, 1, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->gps_roam_zone), 1, 1, 4, 1);
	for (i = 0; i < page->gps_zone_n; i++)
		g_free((char *)zone_labels[i]);
	g_free(zone_labels);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Latitude"), 0, 2, 1, 1);
	page->gps_lat_deg =
		attach_num_entry(GTK_GRID(grid), 2, 1,
				 json_int_field(zone, "Latitude degree", 0), 3);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("°"), 2, 2, 1, 1);
	page->gps_lat_min =
		attach_num_entry(GTK_GRID(grid), 2, 3,
				 json_int_field(zone, "Latitude minutes", 0), 2);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("′"), 4, 2, 1, 1);
	page->gps_lat_centi =
		attach_num_entry(GTK_GRID(grid), 2, 5,
				 json_int_field(zone, "Latitude centi-minute", 0), 2);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("×0.01′"), 6, 2, 1, 1);
	page->gps_lat_hemi = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "North", "South", NULL }));
	lat_h = json_str_field(zone, "Latitude hemisphere", "North");
	gtk_drop_down_set_selected(page->gps_lat_hemi,
				   g_ascii_strcasecmp(lat_h, "South") == 0 ? 1 : 0);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->gps_lat_hemi), 7, 2, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Longitude"), 0, 3, 1, 1);
	page->gps_lon_deg =
		attach_num_entry(GTK_GRID(grid), 3, 1,
				 json_int_field(zone, "Longitude degrees", 0), 3);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("°"), 2, 3, 1, 1);
	page->gps_lon_min =
		attach_num_entry(GTK_GRID(grid), 3, 3,
				 json_int_field(zone, "Longitude minutes", 0), 2);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("′"), 4, 3, 1, 1);
	page->gps_lon_centi =
		attach_num_entry(GTK_GRID(grid), 3, 5,
				 json_int_field(zone, "Longitude centi-minutes", 0), 2);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("×0.01′"), 6, 3, 1, 1);
	page->gps_lon_hemi = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
		(const char *[]){ "East", "West", NULL }));
	lon_h = json_str_field(zone, "Longitude hemisphere", "East");
	gtk_drop_down_set_selected(page->gps_lon_hemi,
				   g_ascii_strcasecmp(lon_h, "West") == 0 ? 1 : 0);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->gps_lon_hemi), 7, 3, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Radius"), 0, 4, 1, 1);
	page->gps_radius =
		attach_num_entry(GTK_GRID(grid), 4, 1, json_int_field(zone, "Radius", 0),
				 5);
	label = gtk_label_new("(radio units)");
	gtk_widget_set_halign(label, GTK_ALIGN_START);
	gtk_grid_attach(GTK_GRID(grid), label, 2, 4, 3, 1);

	page->gps_summary = GTK_LABEL(gtk_label_new(""));
	gtk_label_set_xalign(page->gps_summary, 0.0f);
	gtk_label_set_wrap(page->gps_summary, TRUE);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(page->gps_summary), 0, 5, 8, 1);

	g_signal_connect(page->gps_lat_deg, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lat_min, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lat_centi, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lon_deg, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lon_min, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lon_centi, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_radius, "changed", G_CALLBACK(on_gps_field_changed),
			 page);
	g_signal_connect(page->gps_lat_hemi, "notify::selected",
			 G_CALLBACK(on_gps_dropdown_changed), page);
	g_signal_connect(page->gps_lon_hemi, "notify::selected",
			 G_CALLBACK(on_gps_dropdown_changed), page);
	update_gps_summary(page);
}

static int clamp_int(int v, int lo, int hi)
{
	if (v < lo)
		return lo;
	if (v > hi)
		return hi;
	return v;
}

static void apply_gps_roaming_zone_to_object(OptionalPage *page, cJSON *zone)
{
	int zsel, zidx;
	GtkStringObject *so;
	const char *label;
	cJSON *en;

	if (!page->is_gps_roaming_zone || !zone)
		return;

	if (page->gps_enable) {
		int on = gtk_drop_down_get_selected(page->gps_enable) ? 1 : 0;
		en = cJSON_GetObjectItemCaseSensitive(zone, "Zone enable");
		if (en && cJSON_IsNumber(en))
			cJSON_SetNumberValue(en, on);
		else if (en && cJSON_IsBool(en))
			cJSON_SetBoolValue(en, on);
		else
			set_json_string(zone, "Zone enable", on ? "On" : "Off");
	}
	zsel = page->gps_roam_zone ? (int)gtk_drop_down_get_selected(page->gps_roam_zone)
				   : 0;
	zidx = (zsel >= 0 && zsel < page->gps_zone_n) ? page->gps_zone_indices[zsel]
						      : ROAM_UNUSED;
	set_json_number(zone, "Roaming zone index", zidx);

	set_json_number(zone, "Latitude degree",
			clamp_int(entry_int(page->gps_lat_deg, 0), 0, 90));
	set_json_number(zone, "Latitude minutes",
			clamp_int(entry_int(page->gps_lat_min, 0), 0, 59));
	set_json_number(zone, "Latitude centi-minute",
			clamp_int(entry_int(page->gps_lat_centi, 0), 0, 99));
	if (page->gps_lat_hemi) {
		so = gtk_drop_down_get_selected_item(page->gps_lat_hemi);
		label = so ? gtk_string_object_get_string(so) : "North";
		set_json_string(zone, "Latitude hemisphere", label);
	}

	set_json_number(zone, "Longitude degrees",
			clamp_int(entry_int(page->gps_lon_deg, 0), 0, 180));
	set_json_number(zone, "Longitude minutes",
			clamp_int(entry_int(page->gps_lon_min, 0), 0, 59));
	set_json_number(zone, "Longitude centi-minutes",
			clamp_int(entry_int(page->gps_lon_centi, 0), 0, 99));
	if (page->gps_lon_hemi) {
		so = gtk_drop_down_get_selected_item(page->gps_lon_hemi);
		label = so ? gtk_string_object_get_string(so) : "East";
		set_json_string(zone, "Longitude hemisphere", label);
	}

	set_json_number(zone, "Radius",
			clamp_int(entry_int(page->gps_radius, 0), 0, 65535));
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
	else if (section_name &&
		 g_ascii_strcasecmp(section_name, "GPS roaming zone") == 0)
		fill_gps_roaming_zone_editor(page, item, page->bank_detail);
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
		} else if (page->is_gps_roaming_zone) {
			apply_gps_roaming_zone_to_object(page, item);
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
		"of roaming channels; GPS roaming zones edit lat/lon, radius, and the "
		"linked roaming zone. Bitmaps update on Apply.");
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
