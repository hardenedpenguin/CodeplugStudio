#define _DEFAULT_SOURCE

#include "app.h"
#include "cps_serial.h"
#include "cps_userdb.h"
#include "cps_version.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

void cps_gtk_set_status(AppState *st, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	gtk_label_set_text(st->status, buf);
}

void cps_gtk_toast(AppState *st, const char *msg)
{
	adw_toast_overlay_add_toast(st->toasts, adw_toast_new(msg));
}

void cps_gtk_set_dirty(AppState *st, int dirty)
{
	char title[256];
	st->dirty = dirty ? 1 : 0;
	if (st->path && st->path[0])
		snprintf(title, sizeof(title), "%s%s — %s", dirty ? "• " : "",
			 st->path, CPS_APP_NAME);
	else
		snprintf(title, sizeof(title), "%s%s", dirty ? "• Untitled — " : "",
			 CPS_APP_NAME);
	gtk_window_set_title(GTK_WINDOW(st->win), title);
}

static void nav_set_visible(GtkWidget *btn, int visible)
{
	if (btn)
		gtk_widget_set_visible(btn, !!visible);
}

static int nav_page_allowed(AppState *st, GtkWidget *page, uint32_t caps, int optional)
{
	if (!page)
		return 0;
	if (page == st->channels_host)
		return 1;
	if (page == st->settings_host)
		return !!(caps & CPS_CAP_SETTINGS);
	if (page == st->bands_host)
		return !!(caps & CPS_CAP_BAND_PLANS);
	if (page == st->contacts_host)
		return !!(caps & CPS_CAP_CONTACTS);
	if (page == st->zones_host)
		return !!(caps & CPS_CAP_ZONES);
	if (page == st->radio_ids_host)
		return !!(caps & CPS_CAP_RADIO_IDS);
	if (page == st->scan_lists_host)
		return !!(caps & CPS_CAP_SCAN_LISTS);
	if (page == st->rx_groups_host)
		return !!(caps & CPS_CAP_RX_GROUPS);
	if (page == st->optional_host)
		return optional;
	return 0;
}

static void page_reload_on_show(AppState *st, GtkWidget *page)
{
	if (page == st->settings_host)
		cps_gtk_settings_reload(st);
	else if (page == st->bands_host)
		cps_gtk_bands_reload(st);
}

static void nav_sync_active(AppState *st)
{
	GtkWidget *visible;
	struct {
		GtkWidget *btn;
		GtkWidget *page;
	} map[] = {
		{ st->nav_channels, st->channels_host },
		{ st->nav_settings, st->settings_host },
		{ st->nav_bands, st->bands_host },
		{ st->nav_contacts, st->contacts_host },
		{ st->nav_zones, st->zones_host },
		{ st->nav_radio_ids, st->radio_ids_host },
		{ st->nav_scan, st->scan_lists_host },
		{ st->nav_rx_groups, st->rx_groups_host },
		{ st->nav_optional, st->optional_host },
	};

	if (!st->stack)
		return;
	visible = adw_view_stack_get_visible_child(st->stack);
	for (guint i = 0; i < G_N_ELEMENTS(map); i++) {
		if (!map[i].btn)
			continue;
		g_signal_handlers_block_matched(map[i].btn, G_SIGNAL_MATCH_DATA, 0, 0,
						NULL, NULL, st);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(map[i].btn),
					     visible && map[i].page == visible);
		g_signal_handlers_unblock_matched(map[i].btn, G_SIGNAL_MATCH_DATA, 0, 0,
						  NULL, NULL, st);
	}
}

void cps_gtk_update_capability_pages(AppState *st)
{
	uint32_t caps = 0;
	int optional = 0;
	int show_settings, show_bands, show_contacts, show_zones;
	int show_rids, show_scan, show_rxg;
	int show_digital, show_memory, show_radio;
	GtkWidget *visible;

	if (st->session && st->session->backend) {
		caps = st->session->backend->capabilities;
		optional = st->session->backend->get_optional_json != NULL;
	}

	show_settings = !!(caps & CPS_CAP_SETTINGS);
	show_bands = !!(caps & CPS_CAP_BAND_PLANS);
	show_contacts = !!(caps & CPS_CAP_CONTACTS);
	show_zones = !!(caps & CPS_CAP_ZONES);
	show_rids = !!(caps & CPS_CAP_RADIO_IDS);
	show_scan = !!(caps & CPS_CAP_SCAN_LISTS);
	show_rxg = !!(caps & CPS_CAP_RX_GROUPS);

	if (st->btn_callsigns) {
		int show_cs = !!(caps & CPS_CAP_CALLSIGN_DB) && st->session &&
			      st->session->backend &&
			      st->session->backend->write_callsign_db;
		gtk_widget_set_visible(st->btn_callsigns, show_cs);
	}

	nav_set_visible(st->nav_channels, 1);
	nav_set_visible(st->nav_settings, show_settings);
	nav_set_visible(st->nav_bands, show_bands);
	nav_set_visible(st->nav_contacts, show_contacts);
	nav_set_visible(st->nav_zones, show_zones);
	nav_set_visible(st->nav_radio_ids, show_rids);
	nav_set_visible(st->nav_scan, show_scan);
	nav_set_visible(st->nav_rx_groups, show_rxg);
	nav_set_visible(st->nav_optional, optional);

	show_memory = show_settings || show_bands || show_zones || show_scan || 1;
	show_digital = show_contacts || show_rxg;
	show_radio = show_rids || optional;
	nav_set_visible(st->nav_grp_memory, show_memory);
	nav_set_visible(st->nav_grp_digital, show_digital);
	nav_set_visible(st->nav_grp_radio, show_radio);

	if (!st->stack || !st->channels_host)
		return;
	visible = adw_view_stack_get_visible_child(st->stack);
	if (visible && !nav_page_allowed(st, visible, caps, optional))
		adw_view_stack_set_visible_child(st->stack, st->channels_host);
	nav_sync_active(st);
}

void cps_gtk_refresh_all(AppState *st)
{
	cps_gtk_update_capability_pages(st);
	cps_gtk_channels_reload(st);
	cps_gtk_settings_reload(st);
	cps_gtk_bands_reload(st);
	cps_gtk_contacts_reload(st);
	cps_gtk_zones_reload(st);
	cps_gtk_radio_ids_reload(st);
	cps_gtk_scan_lists_reload(st);
	cps_gtk_rx_groups_reload(st);
	cps_gtk_optional_reload(st);
}

static const char *backend_for_path(const char *path)
{
	size_t n;
	if (!path)
		return NULL;
	n = strlen(path);
	if (n >= 5 && strcasecmp(path + n - 5, ".h3cp") == 0)
		return "nicfw";
	if (n >= 5 && strcasecmp(path + n - 5, ".atcp") == 0)
		return "anytone";
	if (n >= 6 && strcasecmp(path + n - 6, ".tytcp") == 0)
		return "tyt";
	if (n >= 4 && strcasecmp(path + n - 4, ".rdt") == 0)
		return "tyt";
	if (n >= 5 && strcasecmp(path + n - 5, ".rdcp") == 0)
		return "radioddity";
	if (n >= 6 && strcasecmp(path + n - 6, ".ogdcp") == 0)
		return "opengd77";
	if (n >= 5 && strcasecmp(path + n - 5, ".rfcp") == 0)
		return "radiofoundry";
	if (n >= 6 && strcasecmp(path + n - 6, ".d32cp") == 0)
		return "dm32uv";
	if (n >= 6 && strcasecmp(path + n - 6, ".g73cp") == 0)
		return "gd73";
	if (n >= 6 && strcasecmp(path + n - 6, ".d18cp") == 0)
		return "dr1801uv";
	if (n >= 5 && strcasecmp(path + n - 5, ".rtxc") == 0)
		return "openrtx";
	if (n >= 6 && strcasecmp(path + n - 6, ".orxcp") == 0)
		return "openrtx";
	if (n >= 5 && strcasecmp(path + n - 5, ".json") == 0)
		return "nicfw";
	return NULL;
}

static void session_close(AppState *st)
{
	if (st->session && st->session->backend)
		st->session->backend->close(st->session);
	st->session = NULL;
}

static int session_open_offline(AppState *st, const char *backend_id)
{
	const struct cps_backend *b = cps_backend_find(backend_id);
	struct cps_session *s = NULL;

	if (!b)
		return -1;
	session_close(st);
	if (b->open(&s, "-") != 0)
		return -1;
	st->session = s;
	return 0;
}

typedef struct {
	AppState *st;
	struct cps_session *session;
	const struct cps_backend *backend;
	char backend_id[32];
	char device[128];
	int is_write;
	uint32_t io_mask; /* 0 = full via read_all/write_all */
	int verify; /* after write: re-read and compare dump images */
	int result;
	char verify_msg[96];

	GMutex prog_lock;
	unsigned long done;
	unsigned long total;
	char msg[64];
	guint progress_idle;
} IoJob;

static void progress_begin(AppState *st, const char *label)
{
	gtk_progress_bar_set_fraction(st->progress, 0);
	gtk_progress_bar_set_show_text(st->progress, TRUE);
	gtk_progress_bar_set_text(st->progress, label);
	gtk_widget_set_visible(st->progress_box, TRUE);
}

static void progress_end(AppState *st)
{
	gtk_widget_set_visible(st->progress_box, FALSE);
}

static void set_actions_sensitive(AppState *st, gboolean sensitive)
{
	static const char *const names[] = {
		"open", "save", "save_as", "read", "write", "write_callsigns", "quit",
		NULL
	};

	for (int i = 0; names[i]; i++) {
		GAction *a = g_action_map_lookup_action(G_ACTION_MAP(st->app), names[i]);
		if (a)
			g_simple_action_set_enabled(G_SIMPLE_ACTION(a), sensitive);
	}
}

static void set_io_busy(AppState *st, int busy)
{
	st->io_busy = busy ? 1 : 0;
	set_actions_sensitive(st, !busy);
}

static gboolean progress_idle_cb(gpointer data)
{
	IoJob *job = data;
	unsigned long done, total;
	char msg[64];

	g_mutex_lock(&job->prog_lock);
	done = job->done;
	total = job->total;
	snprintf(msg, sizeof(msg), "%s", job->msg);
	job->progress_idle = 0;
	g_mutex_unlock(&job->prog_lock);

	gtk_progress_bar_set_fraction(job->st->progress,
				      total ? (double)done / (double)total : 0);
	if (total > 0) {
		char text[96];
		if (msg[0])
			snprintf(text, sizeof(text), "%s %lu/%lu", msg, done, total);
		else
			snprintf(text, sizeof(text), "%lu / %lu", done, total);
		gtk_progress_bar_set_text(job->st->progress, text);
	} else if (msg[0]) {
		gtk_progress_bar_set_text(job->st->progress, msg);
	}
	gtk_widget_set_visible(job->st->progress_box, TRUE);
	return G_SOURCE_REMOVE;
}

static void progress_from_worker(unsigned long done, unsigned long total, const char *msg,
				 void *ud)
{
	IoJob *job = ud;

	g_mutex_lock(&job->prog_lock);
	job->done = done;
	job->total = total;
	if (msg && msg[0])
		snprintf(job->msg, sizeof(job->msg), "%s", msg);
	else
		job->msg[0] = '\0';
	if (!job->progress_idle)
		job->progress_idle = g_idle_add(progress_idle_cb, job);
	g_mutex_unlock(&job->prog_lock);
}

static gboolean io_finished_cb(gpointer data)
{
	IoJob *job = data;
	AppState *st = job->st;

	g_mutex_lock(&job->prog_lock);
	if (job->progress_idle) {
		g_source_remove(job->progress_idle);
		job->progress_idle = 0;
	}
	g_mutex_unlock(&job->prog_lock);

	progress_end(st);
	set_io_busy(st, 0);

	if (job->is_write) {
		if (job->result != 0) {
			if (job->verify_msg[0]) {
				cps_gtk_toast(st, job->verify_msg);
				cps_gtk_set_status(st, "%s", job->verify_msg);
			} else {
				cps_gtk_toast(st, "Write failed");
				cps_gtk_set_status(st, "Write failed");
			}
		} else {
			cps_gtk_set_dirty(st, 0);
			if (job->verify) {
				cps_gtk_set_status(st, "Write verified OK");
				cps_gtk_toast(st, "Write verified OK");
			} else {
				cps_gtk_set_status(st, "Write complete");
				cps_gtk_toast(st, "Write complete");
			}
		}
	} else if (job->result != 0) {
		cps_gtk_toast(st, "Read failed — check cable, radio power, and port");
		session_close(st);
		cps_gtk_refresh_all(st);
		cps_gtk_set_status(st, "Read failed");
	} else {
		cps_gtk_set_dirty(st, 0);
		cps_gtk_refresh_all(st);
		if (job->io_mask && !(job->io_mask & CPS_IO_CONTACTS))
			cps_gtk_set_status(st,
					   "Read complete (%s on %s) — digital contacts skipped",
					   job->backend_id, job->device);
		else
			cps_gtk_set_status(st, "Read complete (%s on %s)", job->backend_id,
					   job->device);
	}

	g_mutex_clear(&job->prog_lock);
	g_free(job);
	return G_SOURCE_REMOVE;
}

static int files_identical_gtk(const char *a, const char *b)
{
	FILE *fa = fopen(a, "rb");
	FILE *fb = fopen(b, "rb");
	unsigned char ba[8192], bb[8192];
	size_t na, nb;

	if (!fa || !fb) {
		if (fa)
			fclose(fa);
		if (fb)
			fclose(fb);
		return 0;
	}
	for (;;) {
		na = fread(ba, 1, sizeof(ba), fa);
		nb = fread(bb, 1, sizeof(bb), fb);
		if (na != nb || memcmp(ba, bb, na) != 0) {
			fclose(fa);
			fclose(fb);
			return 0;
		}
		if (na == 0)
			break;
	}
	fclose(fa);
	fclose(fb);
	return 1;
}

static int verify_after_write(IoJob *job)
{
	char exp_path[] = "/tmp/cps-gtk-verify-exp-XXXXXX";
	char act_path[] = "/tmp/cps-gtk-verify-act-XXXXXX";
	int exp_fd, act_fd;
	const struct cps_backend *b = job->backend;

	if (!b->export_file || !b->read_all) {
		snprintf(job->verify_msg, sizeof(job->verify_msg),
			 "Verify unsupported on this backend");
		return -1;
	}

	/* Sync skipped contact banks into expected image (AnyTone selective). */
	if (job->io_mask && !(job->io_mask & CPS_IO_CONTACTS) && b->read_parts) {
		if (b->read_parts(job->session, CPS_IO_CONTACTS, progress_from_worker,
				  job) != 0) {
			snprintf(job->verify_msg, sizeof(job->verify_msg),
				 "Verify failed: could not sync contacts");
			return -1;
		}
	}

	exp_fd = mkstemp(exp_path);
	act_fd = mkstemp(act_path);
	if (exp_fd < 0 || act_fd < 0) {
		if (exp_fd >= 0) {
			close(exp_fd);
			unlink(exp_path);
		}
		if (act_fd >= 0) {
			close(act_fd);
			unlink(act_path);
		}
		snprintf(job->verify_msg, sizeof(job->verify_msg), "Verify failed: tempfile");
		return -1;
	}
	close(exp_fd);
	close(act_fd);

	if (b->export_file(job->session, exp_path) != 0) {
		unlink(exp_path);
		unlink(act_path);
		snprintf(job->verify_msg, sizeof(job->verify_msg),
			 "Verify failed: export expected");
		return -1;
	}
	if (b->read_all(job->session, progress_from_worker, job) != 0) {
		unlink(exp_path);
		unlink(act_path);
		snprintf(job->verify_msg, sizeof(job->verify_msg),
			 "Verify failed: read-back");
		return -1;
	}
	if (b->export_file(job->session, act_path) != 0) {
		unlink(exp_path);
		unlink(act_path);
		snprintf(job->verify_msg, sizeof(job->verify_msg),
			 "Verify failed: export actual");
		return -1;
	}
	if (!files_identical_gtk(exp_path, act_path)) {
		unlink(exp_path);
		unlink(act_path);
		snprintf(job->verify_msg, sizeof(job->verify_msg),
			 "Verify FAILED: radio differs from written image");
		return -1;
	}
	unlink(exp_path);
	unlink(act_path);
	return 0;
}

static gpointer io_thread(gpointer data)
{
	IoJob *job = data;

	if (job->is_write) {
		if (job->io_mask && job->backend->write_parts)
			job->result = job->backend->write_parts(job->session, job->io_mask,
							       progress_from_worker, job);
		else
			job->result =
				job->backend->write_all(job->session, progress_from_worker, job);
		if (job->result == 0 && job->verify)
			job->result = verify_after_write(job);
	} else if (job->io_mask && job->backend->read_parts) {
		job->result = job->backend->read_parts(job->session, job->io_mask,
						       progress_from_worker, job);
	} else {
		job->result = job->backend->read_all(job->session, progress_from_worker, job);
	}

	g_idle_add(io_finished_cb, job);
	return NULL;
}

static void start_io_job(AppState *st, struct cps_session *session,
			 const struct cps_backend *backend, const char *device, int is_write,
			 uint32_t io_mask, int verify)
{
	IoJob *job = g_new0(IoJob, 1);

	job->st = st;
	job->session = session;
	job->backend = backend;
	job->is_write = is_write;
	job->io_mask = io_mask;
	job->verify = verify && is_write;
	snprintf(job->backend_id, sizeof(job->backend_id), "%s", backend->id);
	if (device)
		snprintf(job->device, sizeof(job->device), "%s", device);
	g_mutex_init(&job->prog_lock);

	progress_begin(st, is_write ? (verify ? "Writing + verify…" : "Writing…")
				    : "Reading…");
	if (is_write)
		cps_gtk_set_status(st, "Writing via %s…", backend->id);
	else
		cps_gtk_set_status(st, "Reading from %s on %s…", backend->id,
				   device ? device : "?");
	set_io_busy(st, 1);
	g_thread_unref(g_thread_new("cps-io", io_thread, job));
}

typedef struct {
	GMainLoop *loop;
	char *response;
} AlertWait;

static void on_alert_chosen(GObject *src, GAsyncResult *res, gpointer data)
{
	AlertWait *w = data;
	w->response = g_strdup(adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(src), res));
	g_main_loop_quit(w->loop);
}

static char *alert_choose_sync(AppState *st, const char *heading, const char *body,
			       const char *cancel_id, const char *ok_id, const char *ok_label)
{
	AdwDialog *dlg = adw_alert_dialog_new(heading, body);
	AlertWait wait = { 0 };

	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), cancel_id, "Cancel");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), ok_id, ok_label);
	adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), ok_id,
						 ADW_RESPONSE_DESTRUCTIVE);
	adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), cancel_id);
	adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), cancel_id);

	wait.loop = g_main_loop_new(NULL, FALSE);
	adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(st->win), NULL,
				on_alert_chosen, &wait);
	g_main_loop_run(wait.loop);
	g_main_loop_unref(wait.loop);
	return wait.response;
}

/* -1 = cancel, 0 = skip contacts (BASIC), 1 = include contacts (ALL) */
static int ask_contacts_io(AppState *st, const char *heading, const char *body,
			   const char *all_label)
{
	AdwDialog *dlg = adw_alert_dialog_new(heading, body);
	AlertWait wait = { 0 };
	int rc = -1;

	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "basic", "Skip contacts");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "all", all_label);
	adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "basic",
						 ADW_RESPONSE_SUGGESTED);
	adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "basic");
	adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

	wait.loop = g_main_loop_new(NULL, FALSE);
	adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(st->win), NULL,
				on_alert_chosen, &wait);
	g_main_loop_run(wait.loop);
	g_main_loop_unref(wait.loop);

	if (wait.response && strcmp(wait.response, "basic") == 0)
		rc = 0;
	else if (wait.response && strcmp(wait.response, "all") == 0)
		rc = 1;
	g_free(wait.response);
	return rc;
}

static int confirm_discard(AppState *st)
{
	char *resp;
	int ok;

	if (!st->dirty)
		return 1;

	resp = alert_choose_sync(st, "Discard unsaved changes?",
				 "Your codeplug has unsaved edits.", "cancel", "discard",
				 "Discard");
	ok = resp && strcmp(resp, "discard") == 0;
	g_free(resp);
	return ok;
}

static void do_open_path(AppState *st, const char *path)
{
	const char *bid = backend_for_path(path);
	if (!bid) {
		cps_gtk_toast(st, "Unknown file type (use .h3cp, .atcp, .tytcp, .rdt, .rdcp, .ogdcp, .rfcp, .d32cp, .g73cp, .d18cp, .rtxc, or .orxcp)");
		return;
	}
	if (session_open_offline(st, bid) != 0) {
		cps_gtk_toast(st, "Failed to open session");
		return;
	}
	if (st->session->backend->import_file(st->session, path) != 0) {
		cps_gtk_toast(st, "Failed to load file");
		session_close(st);
		return;
	}
	g_free(st->path);
	st->path = g_strdup(path);
	cps_gtk_set_dirty(st, 0);
	cps_gtk_refresh_all(st);
	cps_gtk_set_status(st, "Opened %s (%s)", path, bid);
}

static void on_open_finish(GObject *src, GAsyncResult *res, gpointer data)
{
	AppState *st = data;
	GError *err = NULL;
	GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err);
	char *path;

	if (err) {
		if (!g_error_matches(err, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
			cps_gtk_toast(st, err->message);
		g_error_free(err);
		return;
	}
	path = g_file_get_path(file);
	g_object_unref(file);
	if (path) {
		do_open_path(st, path);
		g_free(path);
	}
}

static void action_open(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	GtkFileDialog *dlg;
	GtkFileFilter *filt;
	(void)a;
	(void)p;

	if (st->io_busy)
		return;
	if (!confirm_discard(st))
		return;

	dlg = gtk_file_dialog_new();
	gtk_file_dialog_set_title(dlg, "Open codeplug");
	filt = gtk_file_filter_new();
	gtk_file_filter_set_name(filt, "Codeplugs");
	gtk_file_filter_add_pattern(filt, "*.h3cp");
	gtk_file_filter_add_pattern(filt, "*.atcp");
	gtk_file_filter_add_pattern(filt, "*.tytcp");
	gtk_file_filter_add_pattern(filt, "*.rdt");
	gtk_file_filter_add_pattern(filt, "*.rdcp");
	gtk_file_filter_add_pattern(filt, "*.ogdcp");
	gtk_file_filter_add_pattern(filt, "*.rfcp");
	gtk_file_filter_add_pattern(filt, "*.d32cp");
	gtk_file_filter_add_pattern(filt, "*.g73cp");
	gtk_file_filter_add_pattern(filt, "*.d18cp");
	gtk_file_filter_add_pattern(filt, "*.rtxc");
	gtk_file_filter_add_pattern(filt, "*.orxcp");
	gtk_file_filter_add_pattern(filt, "*.json");
	gtk_file_dialog_set_default_filter(dlg, filt);
	gtk_file_dialog_open(dlg, GTK_WINDOW(st->win), NULL, on_open_finish, st);
	g_object_unref(dlg);
}

static int do_save_to(AppState *st, const char *path)
{
	if (!st->session || !st->session->backend)
		return -1;
	if (st->session->backend->export_file(st->session, path) != 0)
		return -1;
	g_free(st->path);
	st->path = g_strdup(path);
	cps_gtk_set_dirty(st, 0);
	cps_gtk_set_status(st, "Saved %s", path);
	return 0;
}

static void on_save_finish(GObject *src, GAsyncResult *res, gpointer data)
{
	AppState *st = data;
	GError *err = NULL;
	GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, &err);
	char *path;

	if (err) {
		if (!g_error_matches(err, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
			cps_gtk_toast(st, err->message);
		g_error_free(err);
		return;
	}
	path = g_file_get_path(file);
	g_object_unref(file);
	if (path) {
		if (do_save_to(st, path) != 0)
			cps_gtk_toast(st, "Save failed");
		g_free(path);
	}
}

static void action_save_as(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	GtkFileDialog *dlg;
	(void)a;
	(void)p;

	if (!st->session) {
		cps_gtk_toast(st, "Nothing to save");
		return;
	}
	dlg = gtk_file_dialog_new();
	gtk_file_dialog_set_title(dlg, "Save codeplug");
	if (st->path)
		gtk_file_dialog_set_initial_name(dlg, strrchr(st->path, '/')
							       ? strrchr(st->path, '/') + 1
							       : st->path);
	else if (st->session->backend && strcmp(st->session->backend->id, "anytone") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.atcp");
	else if (st->session->backend && strcmp(st->session->backend->id, "tyt") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.tytcp");
	else if (st->session->backend && strcmp(st->session->backend->id, "radioddity") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.rdcp");
	else if (st->session->backend && strcmp(st->session->backend->id, "opengd77") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.ogdcp");
	else if (st->session->backend &&
		 strcmp(st->session->backend->id, "radiofoundry") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.rfcp");
	else if (st->session->backend && strcmp(st->session->backend->id, "dm32uv") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.d32cp");
	else if (st->session->backend && strcmp(st->session->backend->id, "gd73") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.g73cp");
	else if (st->session->backend && strcmp(st->session->backend->id, "dr1801uv") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.d18cp");
	else if (st->session->backend && strcmp(st->session->backend->id, "openrtx") == 0)
		gtk_file_dialog_set_initial_name(dlg, "codeplug.rtxc");
	else
		gtk_file_dialog_set_initial_name(dlg, "codeplug.h3cp");
	gtk_file_dialog_save(dlg, GTK_WINDOW(st->win), NULL, on_save_finish, st);
	g_object_unref(dlg);
}

static void action_save(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	(void)a;
	(void)p;

	if (!st->session) {
		cps_gtk_toast(st, "Nothing to save");
		return;
	}
	if (st->path && st->path[0]) {
		if (do_save_to(st, st->path) != 0)
			cps_gtk_toast(st, "Save failed");
		return;
	}
	action_save_as(a, p, data);
}

static void action_read(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	char dev[128];
	const struct cps_backend *b = NULL;
	struct cps_session *s = NULL;
	uint32_t io_mask = CPS_IO_ALL;
	(void)a;
	(void)p;

	if (st->io_busy)
		return;
	if (!confirm_discard(st))
		return;

	/* Prefer the backend of the open codeplug (e.g. .h3cp → nicfw) when its
	 * cable is present, so a second AnyTone adapter does not steal Read. */
	if (st->session && st->session->backend && st->session->backend->probe &&
	    st->session->backend->probe(dev, sizeof(dev)) == 0)
		b = st->session->backend;
	if (!b)
		b = cps_backend_autodetect(dev, sizeof(dev));
	if (!b) {
		cps_gtk_toast(st, "No supported radio detected");
		return;
	}

	if (b->read_parts) {
		int choice = ask_contacts_io(
			st, "Read from radio",
			"Skip the digital contact database for a much faster read?\n"
			"Channels, zones, scan lists, and settings are still read.\n"
			"Contacts already on the radio stay unchanged unless you write them later.",
			"Read all");
		if (choice < 0)
			return;
		io_mask = choice == 0 ? CPS_IO_BASIC : CPS_IO_ALL;
	}

	session_close(st);
	/* AnyTone may still be reconnecting after a prior identify/END. */
	if (strcmp(b->id, "anytone") == 0)
		(void)cps_serial_wait_device(dev, 8000);
	if (b->open(&s, dev) != 0) {
		/* ACM index can change across reboot — re-probe once. */
		if (b->probe && b->probe(dev, sizeof(dev)) == 0)
			(void)cps_serial_wait_device(dev, 3000);
		if (b->open(&s, dev) != 0) {
			cps_gtk_toast(st, "Failed to open radio");
			return;
		}
	}
	st->session = s;
	g_free(st->path);
	st->path = NULL;

	start_io_job(st, s, b, dev, 0, io_mask, 0);
}

static int ask_force(AppState *st, const char *err)
{
	char *resp;
	int ok;
	char body[512];

	snprintf(body, sizeof(body), "%s\n\nWrite anyway?", err);
	resp = alert_choose_sync(st, "Write blocked", body, "cancel", "force",
				 "Force write");
	ok = resp && strcmp(resp, "force") == 0;
	g_free(resp);
	return ok;
}

static void action_write(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	const struct cps_backend *b;
	char err[320];
	uint32_t io_mask = CPS_IO_ALL;
	(void)a;
	(void)p;

	if (st->io_busy)
		return;
	if (!st->session || !st->session->backend) {
		cps_gtk_toast(st, "Nothing to write");
		return;
	}
	b = st->session->backend;

	if (st->session->fd < 0) {
		if (!b->connect || b->connect(st->session, NULL) != 0) {
			cps_gtk_toast(st, "No radio detected to write");
			return;
		}
	}

	if (b->write_allowed && b->write_allowed(st->session, err, sizeof(err)) != 0) {
		if (!ask_force(st, err))
			return;
	}

	/* write_allowed may have dropped the fd after an AnyTone END. */
	if (st->session->fd < 0) {
		if (!b->connect || b->connect(st->session, NULL) != 0) {
			cps_gtk_toast(st, "Radio reconnecting — try Write again in a few seconds");
			return;
		}
	}

	if (b->write_parts) {
		int choice = ask_contacts_io(
			st, "Write to radio",
			"Also write the digital contact database?\n"
			"Skip leaves contacts already on the radio unchanged.",
			"Write all");
		if (choice < 0)
			return;
		io_mask = choice == 0 ? CPS_IO_BASIC : CPS_IO_ALL;
	}

	{
		AdwDialog *vdlg = adw_alert_dialog_new(
			"Verify after write?",
			"Re-read the radio and compare to the written image?\n"
			"Takes longer but catches transfer errors.");
		AlertWait wait = { 0 };
		int verify = 0;

		adw_alert_dialog_add_response(ADW_ALERT_DIALOG(vdlg), "cancel", "Cancel");
		adw_alert_dialog_add_response(ADW_ALERT_DIALOG(vdlg), "skip", "Write only");
		adw_alert_dialog_add_response(ADW_ALERT_DIALOG(vdlg), "verify",
					     "Write + verify");
		adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(vdlg), "skip",
							 ADW_RESPONSE_SUGGESTED);
		adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(vdlg), "skip");
		adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(vdlg), "cancel");
		wait.loop = g_main_loop_new(NULL, FALSE);
		adw_alert_dialog_choose(ADW_ALERT_DIALOG(vdlg), GTK_WIDGET(st->win), NULL,
					on_alert_chosen, &wait);
		g_main_loop_run(wait.loop);
		g_main_loop_unref(wait.loop);
		if (!wait.response || strcmp(wait.response, "cancel") == 0) {
			g_free(wait.response);
			return;
		}
		verify = strcmp(wait.response, "verify") == 0;
		g_free(wait.response);
		start_io_job(st, st->session, b, NULL, 1, io_mask, verify);
	}
}

typedef struct {
	AppState *st;
	char *path;
	int force_fetch; /* ensure/refresh XDG cache before write */
	char *country;
	size_t limit;
	uint32_t near_id;
	const struct cps_backend *backend;
	struct cps_session *session;
	int result;
	unsigned long done, total;
	char msg[64];
	guint progress_idle;
	GMutex prog_lock;
} CallsignJob;

static gboolean callsign_finished_cb(gpointer data)
{
	CallsignJob *job = data;
	AppState *st = job->st;

	g_mutex_lock(&job->prog_lock);
	if (job->progress_idle) {
		g_source_remove(job->progress_idle);
		job->progress_idle = 0;
	}
	g_mutex_unlock(&job->prog_lock);

	progress_end(st);
	set_io_busy(st, 0);
	if (job->result != 0) {
		cps_gtk_toast(st, "Callsign DB write failed");
		cps_gtk_set_status(st, "Callsign DB write failed");
	} else {
		cps_gtk_set_status(st, "Callsign DB written");
		cps_gtk_toast(st, "Callsign DB written");
	}
	g_mutex_clear(&job->prog_lock);
	g_free(job->path);
	g_free(job->country);
	g_free(job);
	return G_SOURCE_REMOVE;
}

static gboolean callsign_progress_idle(gpointer data)
{
	CallsignJob *job = data;
	unsigned long done, total;
	char msg[64];

	g_mutex_lock(&job->prog_lock);
	done = job->done;
	total = job->total;
	snprintf(msg, sizeof(msg), "%s", job->msg);
	job->progress_idle = 0;
	g_mutex_unlock(&job->prog_lock);

	gtk_progress_bar_set_fraction(job->st->progress,
				      total ? (double)done / (double)total : 0);
	if (msg[0])
		gtk_progress_bar_set_text(job->st->progress, msg);
	gtk_widget_set_visible(job->st->progress_box, TRUE);
	return G_SOURCE_REMOVE;
}

static void callsign_progress(unsigned long done, unsigned long total, const char *msg,
			      void *ud)
{
	CallsignJob *job = ud;

	g_mutex_lock(&job->prog_lock);
	job->done = done;
	job->total = total;
	if (msg && msg[0])
		snprintf(job->msg, sizeof(job->msg), "%s", msg);
	else
		job->msg[0] = '\0';
	if (!job->progress_idle)
		job->progress_idle = g_idle_add(callsign_progress_idle, job);
	g_mutex_unlock(&job->prog_lock);
}

static void callsign_fetch_progress(unsigned long done, unsigned long total, const char *msg,
				    void *ud)
{
	callsign_progress(done, total, msg && msg[0] ? msg : "download", ud);
}

static gpointer callsign_thread(gpointer data)
{
	CallsignJob *job = data;
	struct cps_callsign_db_opts opts = {
		.limit = job->limit,
		.near_id = job->near_id,
		.country = job->country,
	};
	char cache[512];
	const char *path = job->path;

	if (!path || job->force_fetch) {
		if (cps_userdb_ensure(cache, sizeof(cache), job->force_fetch, -1,
				      callsign_fetch_progress, job) != 0) {
			job->result = -1;
			g_idle_add(callsign_finished_cb, job);
			return NULL;
		}
		g_free(job->path);
		job->path = g_strdup(cache);
		path = job->path;
	}

	job->result = job->backend->write_callsign_db(job->session, path, &opts,
						      callsign_progress, job);
	g_idle_add(callsign_finished_cb, job);
	return NULL;
}

enum {
	CS_SRC_CACHE = 0,
	CS_SRC_FETCH = 1,
	CS_SRC_FILE = 2,
};

typedef struct {
	AppState *st;
	char *file_path;
	GtkDropDown *source;
	GtkLabel *cache_info;
	GtkEntry *country;
	GtkEntry *near;
	GtkSpinButton *limit;
	AdwDialog *dlg;
} CallsignOpts;

static void callsign_opts_free(CallsignOpts *o)
{
	if (!o)
		return;
	g_free(o->file_path);
	g_free(o);
}

static void callsign_update_cache_label(CallsignOpts *o)
{
	char path[512];
	char buf[640];
	long age;

	if (!o || !o->cache_info)
		return;
	if (cps_userdb_cache_path(path, sizeof(path)) != 0) {
		gtk_label_set_text(o->cache_info, "Cache path unavailable");
		return;
	}
	age = cps_userdb_cache_age_sec(path);
	if (age < 0)
		snprintf(buf, sizeof(buf), "Cache: not downloaded yet\n%s", path);
	else if (age < 3600)
		snprintf(buf, sizeof(buf), "Cache: %ld min old\n%s", age / 60L, path);
	else if (age < 86400)
		snprintf(buf, sizeof(buf), "Cache: %ld h old\n%s", age / 3600L, path);
	else
		snprintf(buf, sizeof(buf), "Cache: %ld d old\n%s", age / 86400L, path);
	gtk_label_set_text(o->cache_info, buf);
}

static void callsign_start_job(AppState *st, char *path, int force_fetch, const char *country,
			       size_t limit, uint32_t near_id)
{
	CallsignJob *job;

	if (!st->session || !st->session->backend ||
	    !st->session->backend->write_callsign_db) {
		g_free(path);
		cps_gtk_toast(st, "Callsign DB not supported for this radio");
		return;
	}
	if (st->session->fd < 0) {
		if (!st->session->backend->connect ||
		    st->session->backend->connect(st->session, NULL) != 0) {
			g_free(path);
			cps_gtk_toast(st, "No radio detected for callsign DB write");
			return;
		}
	}

	job = g_new0(CallsignJob, 1);
	job->st = st;
	job->path = path;
	job->force_fetch = force_fetch;
	job->country = country && country[0] ? g_strdup(country) : NULL;
	job->limit = limit;
	job->near_id = near_id;
	job->backend = st->session->backend;
	job->session = st->session;
	g_mutex_init(&job->prog_lock);

	progress_begin(st, force_fetch || !path ? "Downloading user DB…"
						: "Writing callsign DB…");
	cps_gtk_set_status(st, force_fetch || !path ? "Preparing callsign DB…"
						    : "Writing callsign DB…");
	set_io_busy(st, 1);
	g_thread_unref(g_thread_new("cps-callsign", callsign_thread, job));
}

static void callsign_browse_chosen(GObject *src, GAsyncResult *res, gpointer data)
{
	CallsignOpts *o = data;
	GFile *file;
	char *path;

	file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	if (!file)
		return;
	path = g_file_get_path(file);
	g_object_unref(file);
	if (!path)
		return;
	g_free(o->file_path);
	o->file_path = path;
	gtk_drop_down_set_selected(o->source, CS_SRC_FILE);
	{
		char buf[640];
		snprintf(buf, sizeof(buf), "File: %s", path);
		gtk_label_set_text(o->cache_info, buf);
	}
}

static void callsign_browse_clicked(GtkButton *btn, gpointer data)
{
	CallsignOpts *o = data;
	GtkFileDialog *dlg;
	GtkFileFilter *filt;
	(void)btn;

	dlg = gtk_file_dialog_new();
	gtk_file_dialog_set_title(dlg, "RadioID users.json");
	filt = gtk_file_filter_new();
	gtk_file_filter_set_name(filt, "users.json");
	gtk_file_filter_add_pattern(filt, "*.json");
	gtk_file_dialog_set_default_filter(dlg, filt);
	gtk_file_dialog_open(dlg, GTK_WINDOW(o->st->win), NULL, callsign_browse_chosen, o);
}

static void callsign_opts_response(AdwAlertDialog *dlg, GAsyncResult *res, gpointer data)
{
	CallsignOpts *o = data;
	const char *resp = adw_alert_dialog_choose_finish(dlg, res);
	const char *country;
	const char *near_txt;
	size_t limit;
	uint32_t near_id = 0;
	guint src;
	char *path = NULL;
	int force_fetch = 0;

	if (!resp || strcmp(resp, "write") != 0) {
		callsign_opts_free(o);
		return;
	}

	src = gtk_drop_down_get_selected(o->source);
	country = gtk_editable_get_text(GTK_EDITABLE(o->country));
	near_txt = gtk_editable_get_text(GTK_EDITABLE(o->near));
	limit = (size_t)gtk_spin_button_get_value_as_int(o->limit);
	if (near_txt && near_txt[0])
		near_id = (uint32_t)strtoul(near_txt, NULL, 10);

	if (src == CS_SRC_FILE) {
		if (!o->file_path) {
			cps_gtk_toast(o->st, "Choose a users.json file first");
			callsign_opts_free(o);
			return;
		}
		path = g_strdup(o->file_path);
	} else if (src == CS_SRC_FETCH) {
		force_fetch = 1;
	}

	callsign_start_job(o->st, path, force_fetch, country, limit, near_id);
	callsign_opts_free(o);
}

static void action_write_callsigns(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	CallsignOpts *o;
	AdwDialog *dlg;
	GtkWidget *box, *grid, *hint, *browse;
	GtkStringList *sources;
	(void)a;
	(void)p;

	if (st->io_busy)
		return;
	if (!st->session || !st->session->backend ||
	    !st->session->backend->write_callsign_db) {
		cps_gtk_toast(st, "Open a radio that supports callsign DB first");
		return;
	}

	o = g_new0(CallsignOpts, 1);
	o->st = st;

	dlg = adw_alert_dialog_new("Write callsign database", NULL);
	o->dlg = dlg;
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
	adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "write", "Write");
	adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "write",
						 ADW_RESPONSE_SUGGESTED);
	adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "write");
	adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	hint = gtk_label_new(
		"Uses radioid.net users.json (cached under XDG data).\n"
		"Filter by country before capacity clip (usa, germany, …).\n"
		"Limit 0 = radio maximum.");
	gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
	gtk_widget_set_halign(hint, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(box), hint);

	sources = gtk_string_list_new(
		(const char *const[]){ "Use cached radioid.net DB",
				       "Download latest from radioid.net",
				       "Choose local users.json…", NULL });
	o->source = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(sources), NULL));
	gtk_drop_down_set_selected(o->source, CS_SRC_CACHE);
	gtk_box_append(GTK_BOX(box), GTK_WIDGET(o->source));

	o->cache_info = GTK_LABEL(gtk_label_new(NULL));
	gtk_label_set_wrap(o->cache_info, TRUE);
	gtk_widget_set_halign(GTK_WIDGET(o->cache_info), GTK_ALIGN_START);
	gtk_widget_add_css_class(GTK_WIDGET(o->cache_info), "dim-label");
	callsign_update_cache_label(o);
	gtk_box_append(GTK_BOX(box), GTK_WIDGET(o->cache_info));

	browse = gtk_button_new_with_label("Browse…");
	g_signal_connect(browse, "clicked", G_CALLBACK(callsign_browse_clicked), o);
	gtk_box_append(GTK_BOX(box), browse);

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

	o->country = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_placeholder_text(o->country, "Country (optional)");
	gtk_widget_set_hexpand(GTK_WIDGET(o->country), TRUE);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Country"), 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(o->country), 1, 0, 1, 1);

	o->limit = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 500000, 1000));
	gtk_spin_button_set_value(o->limit, 0);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Limit"), 0, 1, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(o->limit), 1, 1, 1, 1);

	o->near = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_placeholder_text(o->near, "DMR ID (optional)");
	gtk_entry_set_input_purpose(o->near, GTK_INPUT_PURPOSE_DIGITS);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Near ID"), 0, 2, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(o->near), 1, 2, 1, 1);

	gtk_box_append(GTK_BOX(box), grid);
	adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), box);

	adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(st->win), NULL,
				(GAsyncReadyCallback)callsign_opts_response, o);
}

static void action_quit(GSimpleAction *a, GVariant *p, gpointer data)
{
	AppState *st = data;
	(void)a;
	(void)p;
	if (st->io_busy)
		return;
	if (!confirm_discard(st))
		return;
	g_application_quit(G_APPLICATION(st->app));
}

static GtkWidget *header_button(const char *label, const char *action)
{
	GtkWidget *btn = gtk_button_new_with_label(label);
	gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), action);
	return btn;
}

static void on_nav_toggled(GtkToggleButton *btn, gpointer data)
{
	AppState *st = data;
	GtkWidget *page;

	if (!gtk_toggle_button_get_active(btn) || !st->stack)
		return;
	page = g_object_get_data(G_OBJECT(btn), "page-widget");
	if (!page)
		return;
	adw_view_stack_set_visible_child(st->stack, page);
	page_reload_on_show(st, page);
	nav_sync_active(st);
}

static GtkWidget *nav_label(const char *text)
{
	GtkWidget *l = gtk_label_new(text);
	gtk_widget_add_css_class(l, "cps-nav-label");
	gtk_widget_set_halign(l, GTK_ALIGN_START);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	return l;
}

static GtkWidget *nav_item(AppState *st, GtkToggleButton *group, const char *label,
			   GtkWidget *page_widget)
{
	GtkWidget *btn = gtk_toggle_button_new_with_label(label);
	gtk_widget_add_css_class(btn, "cps-nav-item");
	gtk_widget_add_css_class(btn, "flat");
	gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
	gtk_widget_set_halign(btn, GTK_ALIGN_FILL);
	g_object_set_data(G_OBJECT(btn), "page-widget", page_widget);
	if (group)
		gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(btn), group);
	g_signal_connect(btn, "toggled", G_CALLBACK(on_nav_toggled), st);
	return btn;
}

static void load_app_css(void)
{
	GtkCssProvider *prov = gtk_css_provider_new();
	static const char *css =
		".cps-nav { min-width: 200px; padding: 12px 8px; }"
		".cps-brand-name { font-weight: 600; font-size: 1.05em; }"
		".cps-brand-sub { opacity: 0.65; font-size: 0.8em; }"
		".cps-nav-label {"
		"  font-size: 0.68em; letter-spacing: 0.08em; opacity: 0.65;"
		"  padding: 10px 10px 4px; margin-top: 6px;"
		"}"
		".cps-nav-item {"
		"  padding: 8px 10px; border-radius: 0;"
		"  border-left: 2px solid transparent;"
		"}"
		".cps-nav-item:checked {"
		"  border-left-color: @accent_color;"
		"  background-color: alpha(@accent_color, 0.12);"
		"}";

	gtk_css_provider_load_from_string(prov, css);
	gtk_style_context_add_provider_for_display(
		gdk_display_get_default(), GTK_STYLE_PROVIDER(prov),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(prov);
}

static void on_activate(GtkApplication *app, gpointer user_data)
{
	AppState *st = user_data;
	AdwToolbarView *tv;
	AdwHeaderBar *hb;
	GtkWidget *shell, *sidebar, *brand, *main_col, *content;
	char detect_buf[256];
	char detect_dev[128];
	const struct cps_backend *auto_b;

	const GActionEntry actions[] = {
		{ "open", action_open, NULL, NULL, NULL, { 0 } },
		{ "save", action_save, NULL, NULL, NULL, { 0 } },
		{ "save_as", action_save_as, NULL, NULL, NULL, { 0 } },
		{ "read", action_read, NULL, NULL, NULL, { 0 } },
		{ "write", action_write, NULL, NULL, NULL, { 0 } },
		{ "write_callsigns", action_write_callsigns, NULL, NULL, NULL, { 0 } },
		{ "quit", action_quit, NULL, NULL, NULL, { 0 } },
	};
	g_action_map_add_action_entries(G_ACTION_MAP(app), actions,
					G_N_ELEMENTS(actions), st);

	load_app_css();

	st->win = ADW_APPLICATION_WINDOW(adw_application_window_new(app));
	gtk_window_set_title(GTK_WINDOW(st->win), "Codeplug Studio");
	gtk_window_set_default_size(GTK_WINDOW(st->win), 1280, 800);
	cps_gtk_set_dirty(st, 0);

	st->toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
	tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
	hb = ADW_HEADER_BAR(adw_header_bar_new());

	adw_header_bar_pack_start(hb, header_button("Open", "app.open"));
	adw_header_bar_pack_start(hb, header_button("Save", "app.save"));
	st->btn_callsigns = header_button("Callsigns", "app.write_callsigns");
	gtk_widget_set_visible(st->btn_callsigns, FALSE);
	adw_header_bar_pack_end(hb, st->btn_callsigns);
	adw_header_bar_pack_end(hb, header_button("Write", "app.write"));
	adw_header_bar_pack_end(hb, header_button("Read", "app.read"));
	adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

	st->stack = ADW_VIEW_STACK(adw_view_stack_new());
	cps_gtk_channels_build(st);
	cps_gtk_settings_build(st);
	cps_gtk_bands_build(st);
	cps_gtk_contacts_build(st);
	cps_gtk_zones_build(st);
	cps_gtk_radio_ids_build(st);
	cps_gtk_scan_lists_build(st);
	cps_gtk_rx_groups_build(st);
	cps_gtk_optional_build(st);
	adw_view_stack_add_titled(st->stack, st->channels_host, "channels", "Channels");
	/* nicFW/TYT use settings_host; AnyTone uses optional_host (schema). */
	adw_view_stack_add_titled(st->stack, st->settings_host, "settings", "Settings");
	adw_view_stack_add_titled(st->stack, st->bands_host, "bands", "Bands");
	adw_view_stack_add_titled(st->stack, st->contacts_host, "contacts", "Contacts");
	adw_view_stack_add_titled(st->stack, st->zones_host, "zones", "Zones");
	adw_view_stack_add_titled(st->stack, st->radio_ids_host, "radio-ids", "Radio IDs");
	adw_view_stack_add_titled(st->stack, st->scan_lists_host, "scan-lists", "Scan");
	adw_view_stack_add_titled(st->stack, st->rx_groups_host, "rx-groups", "RX groups");
	adw_view_stack_add_titled(st->stack, st->optional_host, "optional", "Settings");

	/* Sidebar matches NicFW / AnyTone web apps: brand + grouped nav. */
	sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_add_css_class(sidebar, "cps-nav");
	gtk_widget_add_css_class(sidebar, "sidebar");
	st->nav_box = sidebar;

	brand = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_margin_start(brand, 10);
	gtk_widget_set_margin_end(brand, 10);
	gtk_widget_set_margin_bottom(brand, 8);
	{
		GtkWidget *name = gtk_label_new("Codeplug Studio");
		GtkWidget *sub = gtk_label_new("Multi-radio CPS");
		gtk_widget_add_css_class(name, "cps-brand-name");
		gtk_widget_add_css_class(sub, "cps-brand-sub");
		gtk_widget_set_halign(name, GTK_ALIGN_START);
		gtk_widget_set_halign(sub, GTK_ALIGN_START);
		gtk_box_append(GTK_BOX(brand), name);
		gtk_box_append(GTK_BOX(brand), sub);
	}
	gtk_box_append(GTK_BOX(sidebar), brand);

	st->nav_grp_memory = nav_label("MEMORY");
	gtk_box_append(GTK_BOX(sidebar), st->nav_grp_memory);
	st->nav_channels = nav_item(st, NULL, "Channels", st->channels_host);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->nav_channels), TRUE);
	gtk_box_append(GTK_BOX(sidebar), st->nav_channels);
	/* NicFW CPS order: Channels → Settings → Band plans (same Memory group). */
	st->nav_settings =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Settings", st->settings_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_settings);
	st->nav_bands =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Band plans", st->bands_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_bands);
	st->nav_zones =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Zones", st->zones_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_zones);
	st->nav_scan =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Scan Lists", st->scan_lists_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_scan);

	st->nav_grp_digital = nav_label("DIGITAL");
	gtk_box_append(GTK_BOX(sidebar), st->nav_grp_digital);
	st->nav_contacts =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Contacts", st->contacts_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_contacts);
	st->nav_rx_groups =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "RX Groups", st->rx_groups_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_rx_groups);

	st->nav_grp_radio = nav_label("RADIO");
	gtk_box_append(GTK_BOX(sidebar), st->nav_grp_radio);
	st->nav_radio_ids =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Radio IDs", st->radio_ids_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_radio_ids);
	st->nav_optional =
		nav_item(st, GTK_TOGGLE_BUTTON(st->nav_channels), "Optional Settings",
			 st->optional_host);
	gtk_box_append(GTK_BOX(sidebar), st->nav_optional);

	main_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_hexpand(main_col, TRUE);
	gtk_widget_set_vexpand(main_col, TRUE);

	content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_top(content, 8);
	gtk_widget_set_margin_bottom(content, 12);
	gtk_widget_set_margin_start(content, 12);
	gtk_widget_set_margin_end(content, 12);
	gtk_widget_set_hexpand(content, TRUE);
	gtk_widget_set_vexpand(content, TRUE);

	st->progress_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	st->progress = GTK_PROGRESS_BAR(gtk_progress_bar_new());
	gtk_box_append(GTK_BOX(st->progress_box), GTK_WIDGET(st->progress));
	gtk_widget_set_visible(st->progress_box, FALSE);
	gtk_box_append(GTK_BOX(content), st->progress_box);

	gtk_widget_set_vexpand(GTK_WIDGET(st->stack), TRUE);
	gtk_widget_set_hexpand(GTK_WIDGET(st->stack), TRUE);
	gtk_box_append(GTK_BOX(content), GTK_WIDGET(st->stack));

	{
		GtkWidget *status_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_widget_set_margin_top(status_row, 8);
		st->status = GTK_LABEL(gtk_label_new(""));
		gtk_label_set_xalign(st->status, 0);
		gtk_label_set_ellipsize(st->status, PANGO_ELLIPSIZE_END);
		gtk_widget_set_hexpand(GTK_WIDGET(st->status), TRUE);
		gtk_box_append(GTK_BOX(status_row), GTK_WIDGET(st->status));
		gtk_box_append(GTK_BOX(content), status_row);
	}
	gtk_box_append(GTK_BOX(main_col), content);

	shell = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	{
		GtkWidget *nav_scroll = gtk_scrolled_window_new();
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(nav_scroll),
					       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
		gtk_widget_set_size_request(nav_scroll, 220, -1);
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(nav_scroll), sidebar);
		gtk_box_append(GTK_BOX(shell), nav_scroll);
	}
	gtk_box_append(GTK_BOX(shell), gtk_separator_new(GTK_ORIENTATION_VERTICAL));
	gtk_box_append(GTK_BOX(shell), main_col);

	adw_toolbar_view_set_content(tv, shell);
	adw_toast_overlay_set_child(st->toasts, GTK_WIDGET(tv));
	adw_application_window_set_content(st->win, GTK_WIDGET(st->toasts));

	auto_b = cps_backend_autodetect(detect_dev, sizeof(detect_dev));
	if (auto_b)
		snprintf(detect_buf, sizeof(detect_buf), "Detected %s on %s", auto_b->id,
			 detect_dev);
	else
		snprintf(detect_buf, sizeof(detect_buf), "No radio detected");
	cps_gtk_set_status(st, "%s", detect_buf);

	cps_gtk_update_capability_pages(st);
	gtk_window_present(GTK_WINDOW(st->win));
}

int cps_gtk_run(int argc, char **argv)
{
	AppState st;
	int status;
	char *av[1];

	(void)argc;
	memset(&st, 0, sizeof(st));
	st.app = adw_application_new("io.github.hardenedpenguin.CodeplugStudio",
				     G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(st.app, "activate", G_CALLBACK(on_activate), &st);
	/* Drop CLI subcommand args — GApplication would treat "ui" as a file. */
	av[0] = argv[0];
	status = g_application_run(G_APPLICATION(st.app), 1, av);

	session_close(&st);
	g_free(st.path);
	g_object_unref(st.app);
	return status;
}
