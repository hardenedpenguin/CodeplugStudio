#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_userdb.h"
#include "cps_version.h"

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void usage(const char *argv0)
{
	fprintf(stderr,
		"%s %s — multi-radio Linux CPS\n\n"
		"Usage:\n"
		"  %s backends                         List radio backends\n"
		"  %s detect                           Probe USB ports per backend\n"
		"  %s dump -o FILE.{h3cp,atcp,tytcp,rdcp,ogdcp,rfcp,d32cp,g73cp,d18cp,rtxc,orxcp} [-d DEV] [-b BACKEND] [--no-contacts]\n"
		"  %s restore -i FILE.{h3cp,atcp,tytcp,rdcp,ogdcp,rfcp,d32cp,g73cp,d18cp,rtxc,orxcp} [-d DEV] [-b BACKEND] [--force] [--no-contacts]\n"
		"  %s export -i FILE.{h3cp,atcp} -o FILE.json [-b BACKEND]\n"
		"  %s import -i FILE.json -o FILE.{h3cp,atcp} [-b BACKEND]\n"
		"  %s identify [-d DEV] [-b BACKEND]   Ping / identify radio\n"
		"  %s callsign-db [-i users.json] [-d DEV] [-b BACKEND]\n"
		"                 [--fetch] [--fetch-only] [--limit N] [--near ID] [--country NAME]\n"
		"                                      Encode + write callsign DB\n"
		"                                      (AnyTone / TYT UV380 / OpenGD77 / RF / DM-32UV)\n"
		"  %s ui                               Launch GTK frontend\n"
		"  %s version                          Print version\n"
		"  %s help                             This help\n\n"
		"File extension picks the backend when -b is omitted "
		"(.h3cp→nicfw, .atcp→anytone, .tytcp/.rdt→tyt, .rdcp→radioddity, "
		".ogdcp→opengd77, .rfcp→radiofoundry, .d32cp→dm32uv, .g73cp→gd73,\n"
		".d18cp→dr1801uv, .rtxc/.orxcp→openrtx).\n"
		"--no-contacts skips the digital contact DB on AnyTone read/write "
		"(faster; leaves radio contacts unchanged on write).\n"
		"Without -i, callsign-db uses the XDG cache "
		"(~/.local/share/codeplug-studio/users.json), downloading from\n"
		"radioid.net when missing or older than 7 days. --fetch forces a "
		"refresh; --fetch-only downloads and exits.\n"
		"--country filters before capacity clip (e.g. usa, germany, 'United States').\n"
		"Radio capacity is reported; oversized selections are clipped to the device max.\n",
		CPS_APP_NAME, CPS_VERSION, argv0, argv0, argv0, argv0, argv0, argv0,
		argv0, argv0, argv0, argv0, argv0);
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

static int cmd_restore(const char *backend_id, const char *device, const char *in_path,
		       int force, int no_contacts)
{
	char dev[128];
	char err[320];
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
	    strcmp(cmd, "identify") == 0 || strcmp(cmd, "callsign-db") == 0) {
		size_t limit = 0;
		uint32_t near_id = 0;
		int fetch = 0;
		int fetch_only = 0;
		static struct option longopts[] = {
			{ "device", required_argument, 0, 'd' },
			{ "backend", required_argument, 0, 'b' },
			{ "input", required_argument, 0, 'i' },
			{ "output", required_argument, 0, 'o' },
			{ "force", no_argument, 0, 'f' },
			{ "no-contacts", no_argument, 0, 'n' },
			{ "limit", required_argument, 0, 'l' },
			{ "near", required_argument, 0, 'N' },
			{ "country", required_argument, 0, 'C' },
			{ "fetch", no_argument, 0, 'F' },
			{ "fetch-only", no_argument, 0, 'O' },
			{ 0, 0, 0, 0 },
		};
		optind = 2;
		int c;
		while ((c = getopt_long(argc, argv, "d:b:i:o:fnl:N:C:FO", longopts,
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
			default:
				usage(argv[0]);
				return 2;
			}
		}

		if (strcmp(cmd, "dump") == 0)
			return cmd_dump(backend_id, device, out_path, no_contacts);
		if (strcmp(cmd, "restore") == 0)
			return cmd_restore(backend_id, device, in_path, force, no_contacts);
		if (strcmp(cmd, "export") == 0)
			return cmd_export(backend_id, in_path, out_path);
		if (strcmp(cmd, "import") == 0)
			return cmd_import(backend_id, in_path, out_path);
		if (strcmp(cmd, "identify") == 0)
			return cmd_identify(backend_id, device);
		if (strcmp(cmd, "callsign-db") == 0)
			return cmd_callsign_db(backend_id, device, in_path, limit, near_id,
					       country, fetch, fetch_only);
	}

	fprintf(stderr, "Unknown command: %s\n", cmd);
	usage(argv[0]);
	return 1;
}
