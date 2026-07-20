#include "app.h"

#include <stdio.h>

void cps_gtk_zones_reload(AppState *st)
{
	GtkWidget *child, *scroller, *list;
	struct cps_zone zones[256];
	int n;

	while ((child = gtk_widget_get_first_child(st->zones_host)) != NULL)
		gtk_box_remove(GTK_BOX(st->zones_host), child);

	if (!st->session || !st->session->backend || !st->session->backend->list_zones) {
		gtk_box_append(GTK_BOX(st->zones_host),
			       gtk_label_new("Zones are available for AnyTone codeplugs."));
		return;
	}

	n = st->session->backend->list_zones(st->session, zones, 256);
	if (n < 0) {
		gtk_box_append(GTK_BOX(st->zones_host),
			       gtk_label_new("Could not load zones."));
		return;
	}

	{
		char summary[48];
		snprintf(summary, sizeof(summary), "%d zone%s (read-only list)", n,
			 n == 1 ? "" : "s");
		gtk_box_append(GTK_BOX(st->zones_host), gtk_label_new(summary));
	}

	scroller = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_widget_set_margin_top(scroller, 8);
	list = gtk_list_box_new();
	gtk_widget_add_css_class(list, "boxed-list");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);

	for (int i = 0; i < n; i++) {
		char line[96];
		GtkWidget *row, *label;
		snprintf(line, sizeof(line), "#%03d  %-16s  %d channel%s", zones[i].number,
			 zones[i].name, zones[i].nchannels,
			 zones[i].nchannels == 1 ? "" : "s");
		row = gtk_list_box_row_new();
		label = gtk_label_new(line);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	if (n == 0)
		gtk_box_append(GTK_BOX(st->zones_host), gtk_label_new("No zones programmed."));
	gtk_box_append(GTK_BOX(st->zones_host), scroller);
}

void cps_gtk_zones_build(AppState *st)
{
	st->zones_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(st->zones_host, TRUE);
	gtk_widget_set_vexpand(st->zones_host, TRUE);
	cps_gtk_zones_reload(st);
}
