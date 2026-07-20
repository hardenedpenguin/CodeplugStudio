#include "cps_backend.h"
#include "cps_version.h"

#include <adwaita.h>
#include <gtk/gtk.h>

static void on_activate(GtkApplication *app, gpointer user_data)
{
	(void)user_data;

	AdwApplicationWindow *win =
		ADW_APPLICATION_WINDOW(adw_application_window_new(app));
	gtk_window_set_title(GTK_WINDOW(win), CPS_APP_NAME);
	gtk_window_set_default_size(GTK_WINDOW(win), 960, 640);

	AdwToolbarView *tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
	AdwHeaderBar *hb = ADW_HEADER_BAR(adw_header_bar_new());
	adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(box, 24);
	gtk_widget_set_margin_bottom(box, 24);
	gtk_widget_set_margin_start(box, 24);
	gtk_widget_set_margin_end(box, 24);
	gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(box, GTK_ALIGN_CENTER);

	GtkWidget *title = gtk_label_new(NULL);
	gtk_label_set_markup(GTK_LABEL(title),
			     "<span size='xx-large' weight='bold'>" CPS_APP_NAME
			     "</span>");
	gtk_box_append(GTK_BOX(box), title);

	GtkWidget *sub = gtk_label_new(
		"Multi-radio CPS shell — backends registered below.\n"
		"Full editors land as radio cores are ported.");
	gtk_label_set_justify(GTK_LABEL(sub), GTK_JUSTIFY_CENTER);
	gtk_box_append(GTK_BOX(box), sub);

	GString *list = g_string_new("");
	for (const struct cps_backend *const *p = cps_backends(); *p; p++) {
		g_string_append_printf(list, "• %s — %s\n", (*p)->id,
				       (*p)->display_name);
	}
	GtkWidget *backends = gtk_label_new(list->str);
	gtk_label_set_justify(GTK_LABEL(backends), GTK_JUSTIFY_LEFT);
	gtk_box_append(GTK_BOX(box), backends);
	g_string_free(list, TRUE);

	char status_buf[256];
	char dev[128];
	const struct cps_backend *auto_b = cps_backend_autodetect(dev, sizeof(dev));
	if (auto_b)
		snprintf(status_buf, sizeof(status_buf), "Detected: %s on %s",
			 auto_b->id, dev);
	else
		snprintf(status_buf, sizeof(status_buf), "No radio detected");
	GtkWidget *status = gtk_label_new(status_buf);
	gtk_box_append(GTK_BOX(box), status);

	adw_toolbar_view_set_content(tv, box);
	adw_application_window_set_content(win, GTK_WIDGET(tv));
	gtk_window_present(GTK_WINDOW(win));
}

int cps_gtk_run(int argc, char **argv)
{
	AdwApplication *app =
		adw_application_new("io.github.hardenedpenguin.CodeplugStudio",
				    G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return status;
}
