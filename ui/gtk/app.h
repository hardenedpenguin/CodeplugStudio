#ifndef CPS_GTK_APP_H
#define CPS_GTK_APP_H

#include "cps_backend.h"

#include <adwaita.h>
#include <gtk/gtk.h>
#include <string.h>

typedef struct AppState AppState;

struct AppState {
	AdwApplication *app;
	AdwApplicationWindow *win;
	AdwToastOverlay *toasts;
	AdwViewStack *stack;
	GtkLabel *status;
	GtkProgressBar *progress;
	GtkWidget *progress_box;
	GtkWidget *nav_box; /* sidebar groups + items */
	GtkWidget *channels_host;
	GtkWidget *settings_host;
	GtkWidget *bands_host;
	GtkWidget *contacts_host;
	GtkWidget *zones_host;
	GtkWidget *radio_ids_host;
	GtkWidget *scan_lists_host;
	GtkWidget *rx_groups_host;
	GtkWidget *optional_host;

	/* Sidebar buttons (for capability gating / active state). */
	GtkWidget *nav_channels;
	GtkWidget *nav_settings;
	GtkWidget *nav_bands;
	GtkWidget *nav_contacts;
	GtkWidget *nav_zones;
	GtkWidget *nav_radio_ids;
	GtkWidget *nav_scan;
	GtkWidget *nav_rx_groups;
	GtkWidget *nav_optional;
	GtkWidget *nav_grp_memory;
	GtkWidget *nav_grp_digital;
	GtkWidget *nav_grp_radio;

	struct cps_session *session;
	char *path;
	int dirty;
	int io_busy;
	GtkWidget *btn_callsigns; /* CAP_CALLSIGN_DB */
};

void cps_gtk_set_status(AppState *st, const char *fmt, ...)
	__attribute__((format(printf, 2, 3)));
void cps_gtk_set_dirty(AppState *st, int dirty);
void cps_gtk_toast(AppState *st, const char *msg);
void cps_gtk_update_capability_pages(AppState *st);
void cps_gtk_refresh_all(AppState *st);

void cps_gtk_channels_build(AppState *st);
void cps_gtk_channels_reload(AppState *st);

void cps_gtk_settings_build(AppState *st);
void cps_gtk_settings_reload(AppState *st);

void cps_gtk_bands_build(AppState *st);
void cps_gtk_bands_reload(AppState *st);

void cps_gtk_contacts_build(AppState *st);
void cps_gtk_contacts_reload(AppState *st);

void cps_gtk_zones_build(AppState *st);
void cps_gtk_zones_reload(AppState *st);

void cps_gtk_radio_ids_build(AppState *st);
void cps_gtk_radio_ids_reload(AppState *st);

void cps_gtk_scan_lists_build(AppState *st);
void cps_gtk_scan_lists_reload(AppState *st);

void cps_gtk_rx_groups_build(AppState *st);
void cps_gtk_rx_groups_reload(AppState *st);

void cps_gtk_optional_build(AppState *st);
void cps_gtk_optional_reload(AppState *st);

static inline int cps_gtk_is_anytone(AppState *st)
{
	return st->session && st->session->backend &&
	       strcmp(st->session->backend->id, "anytone") == 0;
}

static inline int cps_gtk_is_nicfw(AppState *st)
{
	return st->session && st->session->backend &&
	       strcmp(st->session->backend->id, "nicfw") == 0;
}

static inline int cps_gtk_is_tyt(AppState *st)
{
	return st->session && st->session->backend &&
	       strcmp(st->session->backend->id, "tyt") == 0;
}

static inline int cps_gtk_is_openrtx(AppState *st)
{
	return st->session && st->session->backend &&
	       strcmp(st->session->backend->id, "openrtx") == 0;
}

/* OpenGD77 / OpenUV380 / RadioFoundry open-firmware CPS image. */
static inline int cps_gtk_is_openfw(AppState *st)
{
	return st->session && st->session->backend &&
	       (strcmp(st->session->backend->id, "opengd77") == 0 ||
		strcmp(st->session->backend->id, "radiofoundry") == 0);
}

#endif /* CPS_GTK_APP_H */
