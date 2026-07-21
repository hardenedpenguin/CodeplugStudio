#include "table.h"

static GtkWidget *make_cell(const char *text, const CpsGtkCol *col, int header)
{
	GtkWidget *label = gtk_label_new(text && text[0] ? text : "—");

	gtk_label_set_xalign(GTK_LABEL(label), col->xalign);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	if (col->width_chars > 0)
		gtk_label_set_width_chars(GTK_LABEL(label), col->width_chars);
	if (col->expand)
		gtk_widget_set_hexpand(label, TRUE);
	if (header) {
		gtk_widget_add_css_class(label, "heading");
		gtk_widget_add_css_class(label, "dim-label");
	}
	return label;
}

GtkWidget *cps_gtk_table_row(const CpsGtkCol *cols, const char *const *cells, int ncols,
			     int header)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);

	gtk_widget_set_margin_start(box, 4);
	gtk_widget_set_margin_end(box, 4);
	gtk_widget_set_margin_top(box, header ? 2 : 0);
	gtk_widget_set_margin_bottom(box, header ? 2 : 0);

	for (int i = 0; i < ncols; i++) {
		const char *text = header ? cols[i].title : (cells ? cells[i] : "");
		gtk_box_append(GTK_BOX(box), make_cell(text, &cols[i], header));
	}
	return box;
}

void cps_gtk_table_list_header(GtkListBox *list, const CpsGtkCol *cols, int ncols)
{
	GtkWidget *row = gtk_list_box_row_new();
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
				   cps_gtk_table_row(cols, NULL, ncols, 1));
	gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
	gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
	gtk_widget_add_css_class(row, "header");
	gtk_list_box_append(list, row);
}
