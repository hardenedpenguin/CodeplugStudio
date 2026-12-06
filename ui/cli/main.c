#define _DEFAULT_SOURCE

#include "cps_backend.h"
#include "cps_repeaters.h"
#include "cps_serial.h"
#include "cps_talkgroups.h"
#include "cps_userdb.h"
#include "cps_version.h"

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static void usage(const char *argv0)
{
	fprintf(stderr,
		"%s %s — multi-radio Linux CPS\n\n"
		"Usage:\n"
		"  %s backends                         List radio backends\n"
		"  %s detect                           Probe USB ports per backend\n"
		"  %s dump -o FILE.{h3cp,atcp,tytcp,rdcp,ogdcp,rfcp,d32cp,g73cp,d18cp,rtxc,orxcp} [-d DEV] [-b BACKEND] [--no-contacts]\n"
		"  %s restore -i FILE.{h3cp,atcp,tytcp,rdcp,ogdcp,rfcp,d32cp,g73cp,d18cp,rtxc,orxcp} [-d DEV] [-b BACKEND] [--force] [--no-contacts] [--verify]\n"
		"  %s export -i FILE.{h3cp,atcp} -o FILE.json [-b BACKEND]\n"
		"  %s import -i FILE.json -o FILE.{h3cp,atcp} [-b BACKEND]\n"
		"  %s identify [-d DEV] [-b BACKEND]   Ping / identify radio\n"
		"  %s callsign-db [-i users.json] [-d DEV] [-b BACKEND]\n"
		"                 [--fetch] [--fetch-only] [--limit N] [--near ID] [--country NAME]\n"
		"                                      Encode + write callsign DB\n"
		"                                      (AnyTone / TYT / OpenGD77 / RF / DM-32 / GD-77)\n"
		"  %s import-tg [-i FILE.json|.csv] -o DUMP [--fetch] [--limit N] [-b BACKEND]\n"
		"                                      Import BrandMeister/CSV talkgroups as group contacts\n"
		"  %s import-repeaters -o DUMP (--city CITY [--state ST] | --grid GRID |\n"
		"                 --lat LAT --lon LON) [--radius-mi N] [--radius-km N]\n"
		"                 [--bands 2m,70cm,…] [--mode fm|dmr|all]\n"
		"                 [--limit N] [--fetch] [-b BACKEND]\n"
		"                                      Search Hearham repeaters and add as channels\n"
		"  %s copy-contacts -i SRC.dump -o DST.dump [-b BACKEND]\n"
		"                                      Copy contacts into another dump (same family)\n"
		"  %s copy-channels -i SRC.dump -o DST.dump [-b BACKEND]\n"
		"                                      Overwrite destination channels from source\n"
		"  %s copy-zones -i SRC.dump -o DST.dump [-b BACKEND]\n"
		"                                      Overwrite destination zones from source\n"
		"  %s copy-scan-lists -i SRC.dump -o DST.dump [-b BACKEND]\n"
		"                                      Overwrite destination scan lists from source\n"
		"  %s copy-rx-groups -i SRC.dump -o DST.dump [-b BACKEND]\n"
		"                                      Overwrite destination RX groups from source\n"
		"  %s ui                               Launch GTK frontend\n"
		"  %s version                          Print version\n"
		"  %s help                             This help\n\n"
		"File extension picks the backend when -b is omitted "
		"(.h3cp→nicfw, .atcp→anytone, .tytcp/.rdt→tyt, .rdcp→radioddity, "
		".ogdcp→opengd77, .rfcp→radiofoundry, .d32cp→dm32uv, .g73cp→gd73,\n"
		".d18cp→dr1801uv, .rtxc/.orxcp→openrtx).\n"
		"--no-contacts skips writing the digital contact DB on restore for "
		"AnyTone / TYT / OpenGD77 / RadioFoundry / Radioddity / DM-32 / GD-73 / "
		"DR-1801 (leaves radio contacts unchanged).\n"
		"--verify re-reads the radio after restore and compares to the written image.\n"
		"Without -i, callsign-db uses the XDG cache "
		"(~/.local/share/codeplug-studio/users.json), downloading from\n"
		"radioid.net when missing or older than 7 days. --fetch forces a "
		"refresh; --fetch-only downloads and exits.\n"
		"--country filters before capacity clip (e.g. usa, germany, 'United States').\n"
		"Radio capacity is reported; oversized selections are clipped to the device max.\n"
		"import-repeaters uses Hearham.com (cached under XDG); --fetch refreshes the list.\n"
		"City/state is geocoded via OpenStreetMap Nominatim. Default bands 2m,70cm;\n"
		"default radius 30 mi (--radius-mi preferred; --radius-km still accepted);\n"
		"--mode all imports FM and DMR.\n",
		CPS_APP_NAME, CPS_VERSION, argv0, argv0, argv0, argv0, argv0, argv0,
		argv0, argv0, argv0, argv0, argv0, argv0, argv0, argv0, argv0, argv0,
		argv0, argv0);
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
	return NULL;
}

static void progress_stderr(unsigned long done, unsigned long total, const char *msg,
			    void *ud)
{
	(void)ud;
	fprintf(stderr, "\r%s %lu/%lu", msg ? msg : "progress", done, total);
	if (done >= total)
		fputc('\n', stderr);
	fflush(stderr);
}

static const struct cps_backend *pick_backend(const char *id, char *dev_out,
					     size_t dev_out_sz, int need_device)
{
	const struct cps_backend *b = NULL;

	if (id && id[0]) {
		b = cps_backend_find(id);
		if (!b) {
			fprintf(stderr, "unknown backend: %s\n", id);
			return NULL;
		}
		if (need_device && (!dev_out[0]) && b->probe &&
		    b->probe(dev_out, dev_out_sz) != 0) {
			fprintf(stderr, "no device found for backend %s\n", b->id);
			return NULL;
		}
		return b;
	}

	if (need_device) {
		b = cps_backend_autodetect(dev_out, dev_out_sz);
		if (!b) {
			fprintf(stderr, "No supported radios detected.\n");
			return NULL;
		}
		return b;
	}

	b = cps_backend_find("nicfw");
	if (!b)
		fprintf(stderr, "nicfw backend not registered\n");
	return b;
}

static int cmd_backends(void)
{
	printf("Registered backends:\n");
	for (const struct cps_backend *const *p = cps_backends(); *p; p++) {
		printf("  %-10s  %s  (caps=0x%x)\n", (*p)->id, (*p)->display_name,
		       (*p)->capabilities);
	}
	return 0;
}

static int cmd_detect(void)
{
	int any = 0;
	for (const struct cps_backend *const *p = cps_backends(); *p; p++) {
		char dev[128];
		if ((*p)->probe && (*p)->probe(dev, sizeof(dev)) == 0) {
			printf("%-10s  %s\n", (*p)->id, dev);
			any = 1;
		} else {
			printf("%-10s  (not found)\n", (*p)->id);
		}
	}
	fflush(stdout);
	if (!any) {
		fprintf(stderr, "No supported radios detected.\n");
		return 1;
	}
	return 0;
}

static int cmd_identify(const char *backend_id, const char *device)
{
	char dev[128];
	snprintf(dev, sizeof(dev), "%s", device ? device : "");
	const struct cps_backend *b = pick_backend(backend_id, dev, sizeof(dev), 1);
	struct cps_session *s = NULL;
	struct cps_identity id;

	if (!b)
		return 1;
	if (b->open(&s, device && device[0] ? device : dev) != 0) {
		fprintf(stderr, "failed to open %s\n",
			device && device[0] ? device : (dev[0] ? dev : "(auto)"));
		return 1;
	}
	if (b->identify(s, &id) != 0) {
		fprintf(stderr, "identify failed — is the radio on?\n");
		b->close(s);
		return 1;
	}
	printf("%s / %s", id.vendor, id.model);
	if (id.firmware[0])
		printf("  fw %s", id.firmware);
	printf("  [%s]\n", id.backend_id);
	b->close(s);
	return 0;
}

static int cmd_dump(const char *backend_id, const char *device, const char *out_path,
		    int no_contacts)
{
	char dev[128];
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	uint32_t mask = no_contacts ? CPS_IO_BASIC : CPS_IO_ALL;

	if (!out_path || !out_path[0]) {
		fprintf(stderr, "dump requires -o FILE\n");
		return 1;
	}

	if (!id || !id[0])
		id = backend_for_path(out_path);

	snprintf(dev, sizeof(dev), "%s", device ? device : "");
	b = pick_backend(id, dev, sizeof(dev), 1);
	if (!b)
		return 1;
	if (b->open(&s, device && device[0] ? device : dev) != 0) {
		fprintf(stderr, "failed to open device\n");
		return 1;
	}
	fprintf(stderr, "Reading codeplug via %s%s...\n", b->id,
		no_contacts ? " (no contacts)" : "");
	if (b->read_parts) {
		if (b->read_parts(s, mask, progress_stderr, NULL) != 0) {
			fprintf(stderr, "read failed\n");
			b->close(s);
			return 1;
		}
	} else if (b->read_all(s, progress_stderr, NULL) != 0) {
		fprintf(stderr, "read failed\n");
		b->close(s);
		return 1;
	}
	if (b->export_file(s, out_path) != 0) {
		perror(out_path);
		b->close(s);
		return 1;
	}
	printf("Saved %s\n", out_path);
	b->close(s);
	return 0;
}

static int files_identical(const char *a, const char *b)
{
	FILE *fa, *fb;
	unsigned char ba[8192], bb[8192];
	size_t na, nb;

	fa = fopen(a, "rb");
	fb = fopen(b, "rb");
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

static int cmd_restore(const char *backend_id, const char *device, const char *in_path,
		       int force, int no_contacts, int verify)
{
	char dev[128];
	char err[320];
	char exp_path[] = "/tmp/cps-verify-exp-XXXXXX";
	char act_path[] = "/tmp/cps-verify-act-XXXXXX";
	int exp_fd = -1, act_fd = -1;
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	uint32_t mask = no_contacts ? CPS_IO_BASIC : CPS_IO_ALL;

	if (!in_path || !in_path[0]) {
		fprintf(stderr, "restore requires -i FILE\n");
		return 1;
	}

	if (!id || !id[0])
		id = backend_for_path(in_path);

	snprintf(dev, sizeof(dev), "%s", device ? device : "");
	b = pick_backend(id, dev, sizeof(dev), 1);
	if (!b)
		return 1;
	if (b->open(&s, device && device[0] ? device : dev) != 0) {
		fprintf(stderr, "failed to open device\n");
		return 1;
	}
	if (b->import_file(s, in_path) != 0) {
		perror(in_path);
		b->close(s);
		return 1;
	}
	if (!force && b->write_allowed && b->write_allowed(s, err, sizeof(err)) != 0) {
		fprintf(stderr, "%s\n", err);
		b->close(s);
		return 1;
	}
	fprintf(stderr, "Writing codeplug via %s%s...\n", b->id,
		no_contacts ? " (no contacts)" : "");
	if (b->write_parts) {
		if (b->write_parts(s, mask, progress_stderr, NULL) != 0) {
			fprintf(stderr, "write failed\n");
			b->close(s);
			return 1;
		}
	} else if (b->write_all(s, progress_stderr, NULL) != 0) {
		fprintf(stderr, "write failed\n");
		b->close(s);
		return 1;
	}
	printf("Restored %s\n", in_path);

	if (!verify) {
		b->close(s);
		return 0;
	}

	/* Snapshot intended radio image. For --no-contacts on backends that
	 * selectively skip contact banks (AnyTone), sync those banks from the
	 * radio first so the expected dump matches what was left unchanged. */
	if (no_contacts && b->read_parts) {
		fprintf(stderr, "Verify: syncing radio contacts into expected image...\n");
		if (b->read_parts(s, CPS_IO_CONTACTS, progress_stderr, NULL) != 0) {
			fprintf(stderr, "verify failed: could not sync contacts\n");
			b->close(s);
			return 1;
		}
	}

	exp_fd = mkstemp(exp_path);
	act_fd = mkstemp(act_path);
	if (exp_fd < 0 || act_fd < 0) {
		fprintf(stderr, "verify failed: mkstemp\n");
		if (exp_fd >= 0) {
			close(exp_fd);
			unlink(exp_path);
		}
		if (act_fd >= 0) {
			close(act_fd);
			unlink(act_path);
		}
		b->close(s);
		return 1;
	}
	close(exp_fd);
	close(act_fd);

	if (b->export_file(s, exp_path) != 0) {
		fprintf(stderr, "verify failed: export expected image\n");
		unlink(exp_path);
		unlink(act_path);
		b->close(s);
		return 1;
	}

	fprintf(stderr, "Verify: reading back from radio...\n");
	if (!b->read_all || b->read_all(s, progress_stderr, NULL) != 0) {
		fprintf(stderr, "verify failed: read-back\n");
		unlink(exp_path);
		unlink(act_path);
		b->close(s);
		return 1;
	}
	if (b->export_file(s, act_path) != 0) {
		fprintf(stderr, "verify failed: export actual image\n");
		unlink(exp_path);
		unlink(act_path);
		b->close(s);
		return 1;
	}

	if (!files_identical(exp_path, act_path)) {
		fprintf(stderr, "verify FAILED: radio contents differ from written image\n");
		unlink(exp_path);
		unlink(act_path);
		b->close(s);
		return 1;
	}
	unlink(exp_path);
	unlink(act_path);
	printf("Verified OK\n");
	b->close(s);
	return 0;
}

static void userdb_fetch_progress(unsigned long done, unsigned long total, const char *msg,
				  void *ud)
{
	static unsigned long last_pct = 101;
	unsigned long pct = 0;
	(void)ud;

	if (total)
		pct = (done * 100ul) / total;
	if (total && pct == last_pct && done < total)
		return;
	if (total) {
		last_pct = pct;
		fprintf(stderr, "\r%s: %lu%% (%lu / %lu)", msg ? msg : "download", pct, done,
			total);
	} else if (done) {
		fprintf(stderr, "\r%s: %lu bytes", msg ? msg : "download", done);
	} else if (msg) {
		last_pct = 101;
		fprintf(stderr, "%s…\n", msg);
	}
	fflush(stderr);
}

static int cmd_callsign_db(const char *backend_id, const char *device, const char *in_path,
			   size_t limit, uint32_t near_id, const char *country, int fetch,
			   int fetch_only)
{
	char dev[128];
	char cache[512];
	const char *users_path = in_path;
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_callsign_db_opts opts = {
		.limit = limit,
		.near_id = near_id,
		.country = country,
	};

	if (!users_path || !users_path[0] || fetch_only) {
		if (cps_userdb_ensure(cache, sizeof(cache), fetch || fetch_only, -1,
				      userdb_fetch_progress, NULL) != 0)
			return 1;
		fputc('\n', stderr);
		users_path = cache;
		if (fetch_only) {
			printf("%s\n", users_path);
			return 0;
		}
	} else if (fetch) {
		fprintf(stderr,
			"callsign-db: --fetch ignored when -i is set (using %s)\n",
			users_path);
	}

	if (!id || !id[0])
		id = "anytone";

	snprintf(dev, sizeof(dev), "%s", device ? device : "");
	b = pick_backend(id, dev, sizeof(dev), 1);
	if (!b)
		return 1;
	if (!b->write_callsign_db) {
		fprintf(stderr, "backend %s does not support callsign DB upload\n", b->id);
		return 1;
	}
	if (b->open(&s, device && device[0] ? device : dev) != 0) {
		fprintf(stderr, "failed to open device\n");
		return 1;
	}
	fprintf(stderr, "Writing callsign DB via %s from %s...\n", b->id, users_path);
	if (b->write_callsign_db(s, users_path, &opts, progress_stderr, NULL) != 0) {
		fprintf(stderr, "callsign DB write failed\n");
		b->close(s);
		return 1;
	}
	printf("Callsign DB written\n");
	b->close(s);
	return 0;
}

static int cmd_export(const char *backend_id, const char *in_path, const char *out_path)
{
	char unused[8] = "";
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "export requires -i FILE -o FILE\n");
		return 1;
	}

	if (!id || !id[0]) {
		id = backend_for_path(in_path);
		if (!id)
			id = "nicfw";
	}

	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b)
		return 1;
	/* Offline session: device "-" skips serial open. */
	if (b->open(&s, "-") != 0) {
		fprintf(stderr, "failed to open offline session\n");
		return 1;
	}
	if (b->import_file(s, in_path) != 0) {
		perror(in_path);
		b->close(s);
		return 1;
	}
	if (b->export_file(s, out_path) != 0) {
		perror(out_path);
		b->close(s);
		return 1;
	}
	printf("Exported %s → %s\n", in_path, out_path);
	b->close(s);
	return 0;
}

static int cmd_import_tg(const char *backend_id, const char *in_path, const char *out_path,
			 size_t limit, int fetch)
{
	char unused[8] = "";
	char cache[512];
	const char *tg_path = in_path;
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_talkgroup_db db;
	int n;

	if (!out_path || !out_path[0]) {
		fprintf(stderr, "import-tg requires -o DUMP\n");
		return 1;
	}
	if (!tg_path || !tg_path[0] || fetch) {
		if (cps_tg_ensure(cache, sizeof(cache), fetch, -1, progress_stderr, NULL) !=
		    0)
			return 1;
		fputc('\n', stderr);
		tg_path = cache;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b)
		return 1;
	if (!b->list_contacts || !b->put_contact || !b->import_file || !b->export_file) {
		fprintf(stderr, "backend %s cannot import talkgroups into a dump\n", b->id);
		return 1;
	}
	cps_tg_init(&db);
	if (cps_tg_load_file(&db, tg_path) != 0) {
		fprintf(stderr, "failed to load talkgroups from %s\n", tg_path);
		return 1;
	}
	if (b->open(&s, "-") != 0) {
		cps_tg_free(&db);
		return 1;
	}
	if (b->import_file(s, out_path) != 0) {
		fprintf(stderr, "failed to open dump %s\n", out_path);
		b->close(s);
		cps_tg_free(&db);
		return 1;
	}
	n = cps_tg_import_contacts(s, &db, limit);
	cps_tg_free(&db);
	if (n < 0) {
		b->close(s);
		return 1;
	}
	if (b->export_file(s, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(s);
		return 1;
	}
	printf("Imported %d talkgroups into %s\n", n, out_path);
	b->close(s);
	return 0;
}

static uint32_t parse_rpt_bands(const char *s)
{
	uint32_t bands = 0;
	char buf[128];
	char *tok, *save = NULL;

	if (!s || !s[0])
		return CPS_RPT_BAND_2M | CPS_RPT_BAND_70CM;
	snprintf(buf, sizeof(buf), "%s", s);
	for (tok = strtok_r(buf, ",/| ", &save); tok; tok = strtok_r(NULL, ",/| ", &save)) {
		if (strcasecmp(tok, "2m") == 0 || strcmp(tok, "144") == 0)
			bands |= CPS_RPT_BAND_2M;
		else if (strcasecmp(tok, "70cm") == 0 || strcmp(tok, "440") == 0 ||
			 strcasecmp(tok, "uhf") == 0)
			bands |= CPS_RPT_BAND_70CM;
		else if (strcasecmp(tok, "1.25m") == 0 || strcasecmp(tok, "125cm") == 0 ||
			 strcmp(tok, "220") == 0)
			bands |= CPS_RPT_BAND_125CM;
		else if (strcasecmp(tok, "6m") == 0 || strcmp(tok, "50") == 0)
			bands |= CPS_RPT_BAND_6M;
		else if (strcasecmp(tok, "gmrs") == 0)
			bands |= CPS_RPT_BAND_GMRS;
		else if (strcasecmp(tok, "ham") == 0)
			bands |= CPS_RPT_BAND_HAM;
		else if (strcasecmp(tok, "all") == 0)
			bands |= CPS_RPT_BAND_ALL;
	}
	return bands ? bands : (CPS_RPT_BAND_2M | CPS_RPT_BAND_70CM);
}

static uint32_t parse_rpt_modes(const char *s)
{
	if (!s || !s[0] || strcasecmp(s, "all") == 0)
		return CPS_RPT_MODE_ALL;
	if (strcasecmp(s, "fm") == 0 || strcasecmp(s, "analog") == 0)
		return CPS_RPT_MODE_FM;
	if (strcasecmp(s, "dmr") == 0 || strcasecmp(s, "digital") == 0)
		return CPS_RPT_MODE_DMR;
	return CPS_RPT_MODE_ALL;
}

static int cmd_import_repeaters(const char *backend_id, const char *out_path, int fetch,
				size_t limit, double lat, double lon, const char *grid,
				const char *city, const char *state, double radius_mi,
				const char *bands_s, const char *mode_s)
{
	char unused[8] = "";
	char cache[512];
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_repeater_db all, near;
	struct cps_repeater_query q;
	size_t skipped = 0, n_import;
	int n;

	if (!out_path || !out_path[0]) {
		fprintf(stderr, "import-repeaters requires -o DUMP\n");
		return 1;
	}
	if (city && city[0]) {
		fprintf(stderr, "geocoding %s%s%s…\n", city,
			(state && state[0]) ? ", " : "", (state && state[0]) ? state : "");
		if (cps_rpt_geocode_city_state(city, state, &lat, &lon) != 0) {
			fprintf(stderr, "could not geocode city/state\n");
			return 1;
		}
		fprintf(stderr, "origin %.5f, %.5f\n", lat, lon);
	} else if (grid && grid[0]) {
		if (cps_rpt_grid_to_latlon(grid, &lat, &lon) != 0) {
			fprintf(stderr, "invalid Maidenhead grid: %s\n", grid);
			return 1;
		}
	}
	if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
		fprintf(stderr,
			"import-repeaters requires --city/--state, --grid, or --lat/--lon\n");
		return 1;
	}

	if (cps_rpt_ensure(cache, sizeof(cache), fetch, -1, progress_stderr, NULL) != 0)
		return 1;
	fputc('\n', stderr);

	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b)
		return 1;
	if (!b->list_channels || !b->put_channel || !b->import_file || !b->export_file) {
		fprintf(stderr, "backend %s cannot import repeater channels into a dump\n",
			b->id);
		return 1;
	}

	cps_rpt_init(&all);
	cps_rpt_init(&near);
	if (cps_rpt_load_json(&all, cache) != 0) {
		fprintf(stderr, "failed to load repeater cache %s\n", cache);
		return 1;
	}

	memset(&q, 0, sizeof(q));
	q.lat = lat;
	q.lon = lon;
	q.radius_km = (radius_mi > 0.0 ? radius_mi : 30.0) * CPS_RPT_MI_TO_KM;
	q.bands = parse_rpt_bands(bands_s);
	q.modes = parse_rpt_modes(mode_s);
	q.operational_only = 1;
	if (!(b->capabilities & CPS_CAP_CHANNELS_DMR))
		q.modes &= ~CPS_RPT_MODE_DMR;
	if (!(b->capabilities & CPS_CAP_CHANNELS_ANALOG))
		q.modes &= ~CPS_RPT_MODE_FM;
	if (!q.modes)
		q.modes = CPS_RPT_MODE_ALL;

	if (cps_rpt_filter(&all, &near, &q) != 0) {
		cps_rpt_free(&all);
		return 1;
	}
	cps_rpt_free(&all);

	n_import = near.count;
	if (limit && limit < n_import)
		n_import = limit;
	fprintf(stderr, "repeaters: %zu match within %.1f mi (importing %zu)\n", near.count,
		q.radius_km * CPS_RPT_KM_TO_MI, n_import);

	if (b->open(&s, "-") != 0) {
		cps_rpt_free(&near);
		return 1;
	}
	if (b->import_file(s, out_path) != 0) {
		fprintf(stderr, "failed to open dump %s\n", out_path);
		b->close(s);
		cps_rpt_free(&near);
		return 1;
	}
	n = cps_rpt_import_channels(s, near.items, n_import, &skipped);
	cps_rpt_free(&near);
	if (n < 0) {
		b->close(s);
		return 1;
	}
	if (b->export_file(s, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(s);
		return 1;
	}
	printf("Imported %d repeaters into %s (%zu skipped)\n", n, out_path, skipped);
	b->close(s);
	return 0;
}

static int cmd_copy_contacts(const char *backend_id, const char *in_path,
			     const char *out_path)
{
	char unused[8] = "";
	struct cps_session *src = NULL, *dst = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_contact *list = NULL;
	struct cps_talkgroup_db as_tg;
	int n, i, imported;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "copy-contacts requires -i SRC -o DST\n");
		return 1;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b || !b->list_contacts || !b->put_contact)
		return 1;
	if (b->open(&src, "-") != 0 || b->import_file(src, in_path) != 0) {
		fprintf(stderr, "failed to open source %s\n", in_path);
		if (src)
			b->close(src);
		return 1;
	}
	if (b->open(&dst, "-") != 0 || b->import_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to open destination %s\n", out_path);
		b->close(src);
		if (dst)
			b->close(dst);
		return 1;
	}

	list = calloc(10000, sizeof(*list));
	if (!list) {
		b->close(src);
		b->close(dst);
		return 1;
	}
	n = b->list_contacts(src, list, 10000);
	if (n < 0) {
		free(list);
		b->close(src);
		b->close(dst);
		return 1;
	}

	/* Reuse talkgroup import path for group+private: put as-is via temp TG list
	 * only for groups; for all contacts, put directly skipping duplicate IDs. */
	cps_tg_init(&as_tg);
	for (i = 0; i < n; i++) {
		struct cps_talkgroup tg;
		if (list[i].type != 1 || list[i].id == 0)
			continue;
		memset(&tg, 0, sizeof(tg));
		tg.id = list[i].id;
		snprintf(tg.name, sizeof(tg.name), "%s", list[i].name);
		/* grow via import helper below — collect into db */
		{
			struct cps_talkgroup *items;
			size_t cap = as_tg.cap ? as_tg.cap : 64;
			if (as_tg.count + 1 > as_tg.cap) {
				while (cap < as_tg.count + 1)
					cap *= 2;
				items = realloc(as_tg.items, cap * sizeof(*items));
				if (!items)
					break;
				as_tg.items = items;
				as_tg.cap = cap;
			}
			as_tg.items[as_tg.count++] = tg;
		}
	}
	imported = cps_tg_import_contacts(dst, &as_tg, 0);
	/* Also copy private contacts not already present. */
	{
		struct cps_contact *have = calloc(10000, sizeof(*have));
		int nh = 0, added = 0;
		unsigned char used[10001];

		memset(used, 0, sizeof(used));
		if (have)
			nh = b->list_contacts(dst, have, 10000);
		if (nh < 0)
			nh = 0;
		for (i = 0; i < nh; i++) {
			if (have[i].number >= 1 && have[i].number <= 10000)
				used[have[i].number] = 1;
		}
		for (i = 0; i < n; i++) {
			int j, found = 0, slot = 1;
			if (list[i].type == 1)
				continue; /* already via TG import */
			for (j = 0; j < nh; j++) {
				if (have[j].id == list[i].id &&
				    have[j].type == list[i].type) {
					found = 1;
					break;
				}
			}
			if (found)
				continue;
			while (slot <= 10000 && used[slot])
				slot++;
			if (slot > 10000)
				break;
			{
				struct cps_contact c = list[i];
				c.number = slot;
				if (b->put_contact(dst, &c) == 0) {
					used[slot] = 1;
					added++;
				}
			}
		}
		if (imported < 0)
			imported = 0;
		imported += added;
		free(have);
	}
	cps_tg_free(&as_tg);
	free(list);

	if (b->export_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(src);
		b->close(dst);
		return 1;
	}
	printf("Copied contacts into %s (%d new)\n", out_path, imported < 0 ? 0 : imported);
	b->close(src);
	b->close(dst);
	return 0;
}

static int open_dump_pair(const struct cps_backend *b, const char *in_path,
			  const char *out_path, struct cps_session **src_out,
			  struct cps_session **dst_out)
{
	struct cps_session *src = NULL, *dst = NULL;

	if (b->open(&src, "-") != 0 || b->import_file(src, in_path) != 0) {
		fprintf(stderr, "failed to open source %s\n", in_path);
		if (src)
			b->close(src);
		return -1;
	}
	if (b->open(&dst, "-") != 0 || b->import_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to open destination %s\n", out_path);
		b->close(src);
		if (dst)
			b->close(dst);
		return -1;
	}
	*src_out = src;
	*dst_out = dst;
	return 0;
}

static int cmd_copy_channels(const char *backend_id, const char *in_path,
			     const char *out_path)
{
	char unused[8] = "";
	struct cps_session *src = NULL, *dst = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_channel *list = NULL;
	int n, i, wrote = 0;
	const size_t cap = 4096;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "copy-channels requires -i SRC -o DST\n");
		return 1;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b || !b->list_channels || !b->put_channel)
		return 1;
	if (open_dump_pair(b, in_path, out_path, &src, &dst) != 0)
		return 1;

	list = calloc(cap, sizeof(*list));
	if (!list) {
		b->close(src);
		b->close(dst);
		return 1;
	}
	n = b->list_channels(src, list, cap);
	if (n < 0) {
		free(list);
		b->close(src);
		b->close(dst);
		return 1;
	}
	for (i = 0; i < n; i++) {
		if (list[i].empty)
			continue;
		if (b->put_channel(dst, &list[i]) == 0)
			wrote++;
	}
	free(list);

	if (b->export_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(src);
		b->close(dst);
		return 1;
	}
	printf("Copied %d channels into %s\n", wrote, out_path);
	b->close(src);
	b->close(dst);
	return 0;
}

static int cmd_copy_zones(const char *backend_id, const char *in_path,
			  const char *out_path)
{
	char unused[8] = "";
	struct cps_session *src = NULL, *dst = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_zone *list = NULL;
	int n, i, wrote = 0;
	const size_t cap = 512;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "copy-zones requires -i SRC -o DST\n");
		return 1;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b || !b->list_zones || !b->put_zone)
		return 1;
	if (open_dump_pair(b, in_path, out_path, &src, &dst) != 0)
		return 1;

	list = calloc(cap, sizeof(*list));
	if (!list) {
		b->close(src);
		b->close(dst);
		return 1;
	}
	n = b->list_zones(src, list, cap);
	if (n < 0) {
		free(list);
		b->close(src);
		b->close(dst);
		return 1;
	}
	for (i = 0; i < n; i++) {
		struct cps_zone z = list[i];
		if (b->get_zone) {
			if (b->get_zone(src, list[i].number, &z) != 0)
				continue;
		}
		if (b->put_zone(dst, &z) == 0)
			wrote++;
	}
	free(list);

	if (b->export_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(src);
		b->close(dst);
		return 1;
	}
	printf("Copied %d zones into %s\n", wrote, out_path);
	b->close(src);
	b->close(dst);
	return 0;
}

static int cmd_copy_scan_lists(const char *backend_id, const char *in_path,
			       const char *out_path)
{
	char unused[8] = "";
	struct cps_session *src = NULL, *dst = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_scan_list *list = NULL;
	int n, i, wrote = 0;
	const size_t cap = 512;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "copy-scan-lists requires -i SRC -o DST\n");
		return 1;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b || !b->list_scan_lists || !b->put_scan_list)
		return 1;
	if (open_dump_pair(b, in_path, out_path, &src, &dst) != 0)
		return 1;

	list = calloc(cap, sizeof(*list));
	if (!list) {
		b->close(src);
		b->close(dst);
		return 1;
	}
	n = b->list_scan_lists(src, list, cap);
	if (n < 0) {
		free(list);
		b->close(src);
		b->close(dst);
		return 1;
	}
	for (i = 0; i < n; i++) {
		if (b->put_scan_list(dst, &list[i]) == 0)
			wrote++;
	}
	free(list);

	if (b->export_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(src);
		b->close(dst);
		return 1;
	}
	printf("Copied %d scan lists into %s\n", wrote, out_path);
	b->close(src);
	b->close(dst);
	return 0;
}

static int cmd_copy_rx_groups(const char *backend_id, const char *in_path,
			      const char *out_path)
{
	char unused[8] = "";
	struct cps_session *src = NULL, *dst = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;
	struct cps_rx_group *list = NULL;
	int n, i, wrote = 0;
	const size_t cap = 512;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "copy-rx-groups requires -i SRC -o DST\n");
		return 1;
	}
	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "anytone";
	}
	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b || !b->list_rx_groups || !b->put_rx_group)
		return 1;
	if (open_dump_pair(b, in_path, out_path, &src, &dst) != 0)
		return 1;

	list = calloc(cap, sizeof(*list));
	if (!list) {
		b->close(src);
		b->close(dst);
		return 1;
	}
	n = b->list_rx_groups(src, list, cap);
	if (n < 0) {
		free(list);
		b->close(src);
		b->close(dst);
		return 1;
	}
	for (i = 0; i < n; i++) {
		if (b->put_rx_group(dst, &list[i]) == 0)
			wrote++;
	}
	free(list);

	if (b->export_file(dst, out_path) != 0) {
		fprintf(stderr, "failed to save %s\n", out_path);
		b->close(src);
		b->close(dst);
		return 1;
	}
	printf("Copied %d RX groups into %s\n", wrote, out_path);
	b->close(src);
	b->close(dst);
	return 0;
}

static int cmd_import(const char *backend_id, const char *in_path, const char *out_path)
{
	char unused[8] = "";
	struct cps_session *s = NULL;
	const struct cps_backend *b;
	const char *id = backend_id;

	if (!in_path || !in_path[0] || !out_path || !out_path[0]) {
		fprintf(stderr, "import requires -i FILE -o FILE\n");
		return 1;
	}

	if (!id || !id[0]) {
		id = backend_for_path(out_path);
		if (!id)
			id = backend_for_path(in_path);
		if (!id)
			id = "nicfw";
	}

	b = pick_backend(id, unused, sizeof(unused), 0);
	if (!b)
		return 1;
	if (b->open(&s, "-") != 0) {
		fprintf(stderr, "failed to open offline session\n");
		return 1;
	}
	if (b->import_file(s, in_path) != 0) {
		fprintf(stderr, "failed to import %s\n", in_path);
		b->close(s);
		return 1;
	}
	if (b->export_file(s, out_path) != 0) {
		perror(out_path);
		b->close(s);
		return 1;
	}
	printf("Imported %s → %s\n", in_path, out_path);
	b->close(s);
	return 0;
}

/* Declared in ui/gtk when CPS_HAS_GTK is set; weak stub otherwise. */
int cps_gtk_run(int argc, char **argv) __attribute__((weak));

int cps_gtk_run(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	fprintf(stderr,
		"GTK UI was not linked into this build.\n"
		"Install libgtk-4-dev libadwaita-1-dev and rebuild.\n");
	return 1;
}

int main(int argc, char **argv)
{
	const char *cmd = argc > 1 ? argv[1] : "help";
	const char *device = NULL;
	const char *backend_id = NULL;
	const char *in_path = NULL;
	const char *out_path = NULL;
	const char *country = NULL;
	int force = 0;
	int no_contacts = 0;
	int verify = 0;

	if (strcmp(cmd, "help") == 0 || strcmp(cmd, "-h") == 0 ||
	    strcmp(cmd, "--help") == 0) {
		usage(argv[0]);
		return 0;
	}
	if (strcmp(cmd, "version") == 0 || strcmp(cmd, "--version") == 0) {
		printf("%s %s\n", CPS_BIN_NAME, CPS_VERSION);
		return 0;
	}
	if (strcmp(cmd, "backends") == 0)
		return cmd_backends();
	if (strcmp(cmd, "detect") == 0)
		return cmd_detect();
	if (strcmp(cmd, "ui") == 0)
		return cps_gtk_run(argc, argv);

	if (strcmp(cmd, "dump") == 0 || strcmp(cmd, "restore") == 0 ||
	    strcmp(cmd, "export") == 0 || strcmp(cmd, "import") == 0 ||
	    strcmp(cmd, "identify") == 0 || strcmp(cmd, "callsign-db") == 0 ||
	    strcmp(cmd, "import-tg") == 0 || strcmp(cmd, "import-repeaters") == 0 ||
	    strcmp(cmd, "copy-contacts") == 0 || strcmp(cmd, "copy-channels") == 0 ||
	    strcmp(cmd, "copy-zones") == 0 || strcmp(cmd, "copy-scan-lists") == 0 ||
	    strcmp(cmd, "copy-rx-groups") == 0) {
		size_t limit = 0;
		uint32_t near_id = 0;
		int fetch = 0;
		int fetch_only = 0;
		double lat = 999.0, lon = 999.0, radius_mi = 30.0;
		const char *grid = NULL;
		const char *city = NULL;
		const char *state = NULL;
		const char *bands_s = NULL;
		const char *rpt_mode = NULL;
		static struct option longopts[] = {
			{ "device", required_argument, 0, 'd' },
			{ "backend", required_argument, 0, 'b' },
			{ "input", required_argument, 0, 'i' },
			{ "output", required_argument, 0, 'o' },
			{ "force", no_argument, 0, 'f' },
			{ "no-contacts", no_argument, 0, 'n' },
			{ "verify", no_argument, 0, 'V' },
			{ "limit", required_argument, 0, 'l' },
			{ "near", required_argument, 0, 'N' },
			{ "country", required_argument, 0, 'C' },
			{ "fetch", no_argument, 0, 'F' },
			{ "fetch-only", no_argument, 0, 'O' },
			{ "lat", required_argument, 0, 1001 },
			{ "lon", required_argument, 0, 1002 },
			{ "grid", required_argument, 0, 1003 },
			{ "radius-km", required_argument, 0, 1004 },
			{ "bands", required_argument, 0, 1005 },
			{ "mode", required_argument, 0, 1006 },
			{ "city", required_argument, 0, 1007 },
			{ "state", required_argument, 0, 1008 },
			{ "radius-mi", required_argument, 0, 1009 },
			{ 0, 0, 0, 0 },
		};
		optind = 2;
		int c;
		while ((c = getopt_long(argc, argv, "d:b:i:o:fnVl:N:C:FO", longopts,
					NULL)) != -1) {
			switch (c) {
			case 'd':
				device = optarg;
				break;
			case 'b':
				backend_id = optarg;
				break;
			case 'i':
				in_path = optarg;
				break;
			case 'o':
				out_path = optarg;
				break;
			case 'f':
				force = 1;
				break;
			case 'n':
				no_contacts = 1;
				break;
			case 'V':
				verify = 1;
				break;
			case 'l':
				limit = (size_t)strtoul(optarg, NULL, 10);
				break;
			case 'N':
				near_id = (uint32_t)strtoul(optarg, NULL, 10);
				break;
			case 'C':
				country = optarg;
				break;
			case 'F':
				fetch = 1;
				break;
			case 'O':
				fetch_only = 1;
				break;
			case 1001:
				lat = strtod(optarg, NULL);
				break;
			case 1002:
				lon = strtod(optarg, NULL);
				break;
			case 1003:
				grid = optarg;
				break;
			case 1004:
				/* Legacy km → miles for the shared radius_mi path. */
				radius_mi = strtod(optarg, NULL) * CPS_RPT_KM_TO_MI;
				break;
			case 1005:
				bands_s = optarg;
				break;
			case 1006:
				rpt_mode = optarg;
				break;
			case 1007:
				city = optarg;
				break;
			case 1008:
				state = optarg;
				break;
			case 1009:
				radius_mi = strtod(optarg, NULL);
				break;
			default:
				usage(argv[0]);
				return 2;
			}
		}

		if (strcmp(cmd, "dump") == 0)
			return cmd_dump(backend_id, device, out_path, no_contacts);
		if (strcmp(cmd, "restore") == 0)
			return cmd_restore(backend_id, device, in_path, force, no_contacts,
					   verify);
		if (strcmp(cmd, "export") == 0)
			return cmd_export(backend_id, in_path, out_path);
		if (strcmp(cmd, "import") == 0)
			return cmd_import(backend_id, in_path, out_path);
		if (strcmp(cmd, "identify") == 0)
			return cmd_identify(backend_id, device);
		if (strcmp(cmd, "callsign-db") == 0)
			return cmd_callsign_db(backend_id, device, in_path, limit, near_id,
					       country, fetch, fetch_only);
		if (strcmp(cmd, "import-tg") == 0)
			return cmd_import_tg(backend_id, in_path, out_path, limit, fetch);
		if (strcmp(cmd, "import-repeaters") == 0)
			return cmd_import_repeaters(backend_id, out_path, fetch, limit, lat,
						    lon, grid, city, state, radius_mi,
						    bands_s, rpt_mode);
		if (strcmp(cmd, "copy-contacts") == 0)
			return cmd_copy_contacts(backend_id, in_path, out_path);
		if (strcmp(cmd, "copy-channels") == 0)
			return cmd_copy_channels(backend_id, in_path, out_path);
		if (strcmp(cmd, "copy-zones") == 0)
			return cmd_copy_zones(backend_id, in_path, out_path);
		if (strcmp(cmd, "copy-scan-lists") == 0)
			return cmd_copy_scan_lists(backend_id, in_path, out_path);
		if (strcmp(cmd, "copy-rx-groups") == 0)
			return cmd_copy_rx_groups(backend_id, in_path, out_path);
	}

	fprintf(stderr, "Unknown command: %s\n", cmd);
	usage(argv[0]);
	return 1;
}
