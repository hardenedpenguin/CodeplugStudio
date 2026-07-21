#ifndef CPS_GTK_TABLE_H
#define CPS_GTK_TABLE_H

#include <gtk/gtk.h>

typedef struct {
	const char *title;
	int width_chars; /* label width hint for column alignment */
	float xalign; /* 0.0 left … 1.0 right */
	int expand; /* hexpand the cell */
} CpsGtkCol;

/* Horizontal box of cells (header or data). */
GtkWidget *cps_gtk_table_row(const CpsGtkCol *cols, const char *const *cells, int ncols,
			     int header);

/* Non-activatable header row prepended to a GtkListBox. */
void cps_gtk_table_list_header(GtkListBox *list, const CpsGtkCol *cols, int ncols);

#endif /* CPS_GTK_TABLE_H */
