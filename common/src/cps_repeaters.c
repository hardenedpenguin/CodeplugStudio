#define _DEFAULT_SOURCE

#include "cps_repeaters.h"
#include "cps_http.h"

#include "cJSON.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void cps_rpt_init(struct cps_repeater_db *db)
{
	if (!db)
		return;
	memset(db, 0, sizeof(*db));
}

void cps_rpt_free(struct cps_repeater_db *db)
{
	if (!db)
		return;
	free(db->items);
	memset(db, 0, sizeof(*db));
}

static int ensure_cap(struct cps_repeater_db *db, size_t need)
{
	struct cps_repeater *n;
	size_t cap;

	if (db->cap >= need)
		return 0;
	cap = db->cap ? db->cap : 512;
	while (cap < need)
		cap *= 2;
	n = realloc(db->items, cap * sizeof(*n));
	if (!n)
		return -1;
	db->items = n;
	db->cap = cap;
	return 0;
}

uint16_t cps_rpt_parse_tone(const char *s)
{
	unsigned whole = 0, frac = 0, code = 0;
	char pol = 'N';
	const char *p;

	if (!s || !*s)
		return 0;
	while (*s && isspace((unsigned char)*s))
		s++;
	if (!*s || strcasecmp(s, "off") == 0 || strcasecmp(s, "csq") == 0 ||
	    strcmp(s, "0") == 0 || strcmp(s, "0.0") == 0 || strcmp(s, "0.00") == 0)
		return 0;
	/* Color codes are not tones. */
	if (strncasecmp(s, "CC", 2) == 0)
		return 0;

	if (sscanf(s, "DCS %u %c", &code, &pol) == 2 ||
	    sscanf(s, "dcs %u %c", &code, &pol) == 2) {
		uint16_t w = (uint16_t)(0x8000u | (code & 0x1ffu));
		if (pol == 'I' || pol == 'i')
			w |= 0x4000u;
		return w;
	}
	if (sscanf(s, "DCS%u%c", &code, &pol) >= 1 ||
	    sscanf(s, "D%u%c", &code, &pol) >= 1) {
		uint16_t w = (uint16_t)(0x8000u | (code & 0x1ffu));
		if (pol == 'I' || pol == 'i')
			w |= 0x4000u;
		return w;
	}
	p = s;
	if ((*p == 'D' || *p == 'd') && isdigit((unsigned char)p[1])) {
		code = (unsigned)strtoul(p + 1, NULL, 10);
		uint16_t w = (uint16_t)(0x8000u | (code & 0x1ffu));
		if (strchr(p, 'I') || strchr(p, 'i'))
			w |= 0x4000u;
		return w;
	}
	if (sscanf(s, "%u.%u", &whole, &frac) == 2) {
		if (whole == 0 && frac == 0)
			return 0;
		return (uint16_t)(whole * 10u + (frac % 10u));
	}
	if (sscanf(s, "%u", &whole) == 1) {
		if (whole == 0)
			return 0;
		/* Bare integers like 100 mean 100.0 Hz CTCSS. */
		if (whole < 300)
			return (uint16_t)(whole * 10u);
		return (uint16_t)whole;
	}
	return 0;
}

int cps_rpt_parse_color_code(const char *s)
{
	unsigned cc = 0;

	if (!s || !*s)
		return -1;
	while (*s && isspace((unsigned char)*s))
		s++;
	if (strncasecmp(s, "CC", 2) == 0) {
		cc = (unsigned)strtoul(s + 2, NULL, 10);
		if (cc <= 15)
			return (int)cc;
		return -1;
	}
	return -1;
}

uint32_t cps_rpt_band_for_hz(uint32_t hz)
{
	double mhz = (double)hz / 1e6;

	if (mhz >= 144.0 && mhz <= 148.0)
		return CPS_RPT_BAND_2M;
	if (mhz >= 420.0 && mhz <= 450.0)
		return CPS_RPT_BAND_70CM;
	if (mhz >= 222.0 && mhz <= 225.0)
		return CPS_RPT_BAND_125CM;
	if (mhz >= 50.0 && mhz <= 54.0)
		return CPS_RPT_BAND_6M;
	/* GMRS main / input pairs */
	if ((mhz >= 462.5 && mhz <= 462.75) || (mhz >= 467.5 && mhz <= 467.75))
		return CPS_RPT_BAND_GMRS;
	return 0;
}

double cps_rpt_haversine_km(double lat1, double lon1, double lat2, double lon2)
{
	const double R = 6371.0;
	double p1 = lat1 * M_PI / 180.0;
	double p2 = lat2 * M_PI / 180.0;
	double dp = (lat2 - lat1) * M_PI / 180.0;
	double dl = (lon2 - lon1) * M_PI / 180.0;
	double a = sin(dp / 2.0) * sin(dp / 2.0) +
		   cos(p1) * cos(p2) * sin(dl / 2.0) * sin(dl / 2.0);
	double c = 2.0 * asin(sqrt(a < 0.0 ? 0.0 : (a > 1.0 ? 1.0 : a)));
	return R * c;
}

int cps_rpt_grid_to_latlon(const char *grid, double *lat_out, double *lon_out)
{
	char g[16];
	size_t n, i;
	int lon_field, lat_field, lon_square, lat_square;
	int lon_subsquare = 0, lat_subsquare = 0;
	double lon, lat;
	double lon_width, lat_width;

	if (!grid || !lat_out || !lon_out)
		return -1;
	n = 0;
	for (i = 0; grid[i] && n + 1 < sizeof(g); i++) {
		if (isspace((unsigned char)grid[i]))
			continue;
		g[n++] = (char)toupper((unsigned char)grid[i]);
	}
	g[n] = '\0';
	if (n != 4 && n != 6 && n != 8)
		return -1;
	if (g[0] < 'A' || g[0] > 'R' || g[1] < 'A' || g[1] > 'R')
		return -1;
	if (!isdigit((unsigned char)g[2]) || !isdigit((unsigned char)g[3]))
		return -1;
	lon_field = g[0] - 'A';
	lat_field = g[1] - 'A';
	lon_square = g[2] - '0';
	lat_square = g[3] - '0';
	lon = -180.0 + lon_field * 20.0 + lon_square * 2.0;
	lat = -90.0 + lat_field * 10.0 + lat_square * 1.0;
	lon_width = 2.0;
	lat_width = 1.0;
	if (n >= 6) {
		if (g[4] < 'A' || g[4] > 'X' || g[5] < 'A' || g[5] > 'X')
			return -1;
		lon_subsquare = g[4] - 'A';
		lat_subsquare = g[5] - 'A';
		lon_width = 2.0 / 24.0;
		lat_width = 1.0 / 24.0;
		lon += lon_subsquare * lon_width;
		lat += lat_subsquare * lat_width;
	}
	if (n == 8) {
		if (!isdigit((unsigned char)g[6]) || !isdigit((unsigned char)g[7]))
			return -1;
		lon_width /= 10.0;
		lat_width /= 10.0;
		lon += (g[6] - '0') * lon_width;
		lat += (g[7] - '0') * lat_width;
	}
	*lon_out = lon + lon_width / 2.0;
	*lat_out = lat + lat_width / 2.0;
	return 0;
}

static size_t url_encode_append(char *dst, size_t dst_sz, size_t off, const char *s)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t i;

	if (!dst || !s)
		return off;
	for (i = 0; s[i]; i++) {
		unsigned char c = (unsigned char)s[i];
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
		    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
		    c == '~') {
			if (off + 1 >= dst_sz)
				return dst_sz;
			dst[off++] = (char)c;
		} else if (c == ' ') {
			if (off + 3 >= dst_sz)
				return dst_sz;
			dst[off++] = '%';
			dst[off++] = '2';
			dst[off++] = '0';
		} else {
			if (off + 3 >= dst_sz)
				return dst_sz;
			dst[off++] = '%';
			dst[off++] = hex[c >> 4];
			dst[off++] = hex[c & 0xf];
		}
	}
	if (off < dst_sz)
		dst[off] = '\0';
	return off;
}

int cps_rpt_geocode_city_state(const char *city, const char *state, double *lat_out,
			       double *lon_out)
{
	char query[192];
	char url[512];
	char path[256];
	char *json = NULL;
	long sz = 0;
	FILE *f = NULL;
	cJSON *root = NULL;
	cJSON *item;
	const cJSON *lat_j, *lon_j;
	size_t qlen = 0;
	int fd = -1;
	int rc = -1;
	const char *c = city ? city : "";
	const char *st = state ? state : "";

	if (!lat_out || !lon_out)
		return -1;
	while (*c && isspace((unsigned char)*c))
		c++;
	while (*st && isspace((unsigned char)*st))
		st++;
	if (!*c)
		return -1;

	snprintf(query, sizeof(query), "%s", c);
	qlen = strlen(query);
	if (*st) {
		if (qlen + 2 < sizeof(query)) {
			query[qlen++] = ',';
			query[qlen++] = ' ';
			query[qlen] = '\0';
		}
		strncat(query, st, sizeof(query) - strlen(query) - 1);
	}
	/* Prefer US results for typical amateur city, ST use. */
	if (strlen(query) + 5 < sizeof(query))
		strncat(query, ", USA", sizeof(query) - strlen(query) - 1);

	{
		size_t off = 0;
		const char *prefix =
			"https://nominatim.openstreetmap.org/search?format=json&limit=1&q=";
		off = (size_t)snprintf(url, sizeof(url), "%s", prefix);
		if (off >= sizeof(url))
			return -1;
		off = url_encode_append(url, sizeof(url), off, query);
		if (off >= sizeof(url))
			return -1;
	}

	snprintf(path, sizeof(path), "/tmp/cps-geocode-XXXXXX");
	fd = mkstemp(path);
	if (fd < 0)
		return -1;
	close(fd);

	if (cps_http_download(url, path, NULL, NULL) != 0) {
		unlink(path);
		return -1;
	}

	f = fopen(path, "rb");
	if (!f)
		goto out;
	if (fseek(f, 0, SEEK_END) != 0)
		goto out;
	sz = ftell(f);
	if (sz < 2 || sz > 1 << 20)
		goto out;
	if (fseek(f, 0, SEEK_SET) != 0)
		goto out;
	json = malloc((size_t)sz + 1);
	if (!json)
		goto out;
	if (fread(json, 1, (size_t)sz, f) != (size_t)sz)
		goto out;
	json[sz] = '\0';
	fclose(f);
	f = NULL;

	root = cJSON_Parse(json);
	if (!root || !cJSON_IsArray(root) || cJSON_GetArraySize(root) < 1)
		goto out;
	item = cJSON_GetArrayItem(root, 0);
	lat_j = cJSON_GetObjectItemCaseSensitive(item, "lat");
	lon_j = cJSON_GetObjectItemCaseSensitive(item, "lon");
	if (!cJSON_IsString(lat_j) || !cJSON_IsString(lon_j) || !lat_j->valuestring ||
	    !lon_j->valuestring)
		goto out;
	*lat_out = strtod(lat_j->valuestring, NULL);
	*lon_out = strtod(lon_j->valuestring, NULL);
	if (*lat_out < -90.0 || *lat_out > 90.0 || *lon_out < -180.0 || *lon_out > 180.0)
		goto out;
	rc = 0;

out:
	if (f)
		fclose(f);
	free(json);
	cJSON_Delete(root);
	unlink(path);
	return rc;
}

static void classify_mode(const char *mode, uint8_t *is_fm, uint8_t *is_dmr)
{
	char buf[48];
	size_t i, j = 0;

	*is_fm = 0;
	*is_dmr = 0;
	if (!mode)
		return;
	for (i = 0; mode[i] && j + 1 < sizeof(buf); i++) {
		if (!isspace((unsigned char)mode[i]))
			buf[j++] = (char)toupper((unsigned char)mode[i]);
	}
	buf[j] = '\0';
	if (strstr(buf, "DMR"))
		*is_dmr = 1;
	if (strstr(buf, "FM") || strcmp(buf, "NFM") == 0 || strstr(buf, "P25/FM") ||
	    strstr(buf, "YSF/FM"))
		*is_fm = 1;
	/* Pure DMR rows are not FM. Mixed DMR/FM keeps both. */
	if (*is_dmr && !*is_fm && strstr(buf, "DMR/FM"))
		*is_fm = 1;
}

static int json_num_hz(const cJSON *n, int64_t *out)
{
	if (!n || !out)
		return -1;
	if (cJSON_IsNumber(n)) {
		*out = (int64_t)n->valuedouble;
		return 0;
	}
	if (cJSON_IsString(n) && n->valuestring) {
		*out = (int64_t)strtoll(n->valuestring, NULL, 10);
		return 0;
	}
	return -1;
}

int cps_rpt_load_json(struct cps_repeater_db *db, const char *path)
{
	FILE *f;
	char *buf = NULL;
	long sz;
	cJSON *root, *it;
	size_t got;

	if (!db || !path)
		return -1;
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return -1;
	}
	sz = ftell(f);
	if (sz < 2) {
		fclose(f);
		return -1;
	}
	rewind(f);
	buf = malloc((size_t)sz + 1);
	if (!buf) {
		fclose(f);
		return -1;
	}
	got = fread(buf, 1, (size_t)sz, f);
	fclose(f);
	buf[got] = '\0';

	root = cJSON_Parse(buf);
	free(buf);
	if (!root || !cJSON_IsArray(root)) {
		cJSON_Delete(root);
		return -1;
	}

	cps_rpt_free(db);
	cps_rpt_init(db);

	cJSON_ArrayForEach(it, root)
	{
		struct cps_repeater r;
		const cJSON *jc, *jf, *jo, *jlat, *jlon, *jm, *jen, *jde, *jop, *jcity;
		int64_t freq = 0, offset = 0;
		int cc;

		if (!cJSON_IsObject(it))
			continue;
		memset(&r, 0, sizeof(r));
		jc = cJSON_GetObjectItemCaseSensitive(it, "callsign");
		jf = cJSON_GetObjectItemCaseSensitive(it, "frequency");
		jo = cJSON_GetObjectItemCaseSensitive(it, "offset");
		jlat = cJSON_GetObjectItemCaseSensitive(it, "latitude");
		jlon = cJSON_GetObjectItemCaseSensitive(it, "longitude");
		jm = cJSON_GetObjectItemCaseSensitive(it, "mode");
		jen = cJSON_GetObjectItemCaseSensitive(it, "encode");
		jde = cJSON_GetObjectItemCaseSensitive(it, "decode");
		jop = cJSON_GetObjectItemCaseSensitive(it, "operational");
		jcity = cJSON_GetObjectItemCaseSensitive(it, "city");

		if (!cJSON_IsString(jc) || !jc->valuestring || !jc->valuestring[0])
			continue;
		if (json_num_hz(jf, &freq) != 0 || freq <= 0)
			continue;
		(void)json_num_hz(jo, &offset);
		if (!cJSON_IsNumber(jlat) || !cJSON_IsNumber(jlon))
			continue;

		snprintf(r.callsign, sizeof(r.callsign), "%s", jc->valuestring);
		if (cJSON_IsString(jcity) && jcity->valuestring)
			snprintf(r.city, sizeof(r.city), "%s", jcity->valuestring);
		if (cJSON_IsString(jm) && jm->valuestring)
			snprintf(r.mode, sizeof(r.mode), "%s", jm->valuestring);
		r.rx_hz = (uint32_t)freq;
		r.tx_hz = (uint32_t)(freq + offset);
		r.lat = jlat->valuedouble;
		r.lon = jlon->valuedouble;
		r.operational = 1;
		if (cJSON_IsNumber(jop))
			r.operational = jop->valueint ? 1 : 0;
		else if (cJSON_IsBool(jop))
			r.operational = cJSON_IsTrue(jop) ? 1 : 0;

		classify_mode(r.mode, &r.is_fm, &r.is_dmr);
		if (!r.is_fm && !r.is_dmr)
			continue;

		if (cJSON_IsString(jen) && jen->valuestring) {
			cc = cps_rpt_parse_color_code(jen->valuestring);
			if (cc >= 0) {
				r.color_code = (uint8_t)cc;
				r.is_dmr = 1;
			} else {
				r.tx_tone = cps_rpt_parse_tone(jen->valuestring);
			}
		}
		if (cJSON_IsString(jde) && jde->valuestring) {
			cc = cps_rpt_parse_color_code(jde->valuestring);
			if (cc >= 0) {
				r.color_code = (uint8_t)cc;
				r.is_dmr = 1;
			} else {
				r.rx_tone = cps_rpt_parse_tone(jde->valuestring);
			}
		}

		if (ensure_cap(db, db->count + 1) != 0) {
			cJSON_Delete(root);
			return -1;
		}
		db->items[db->count++] = r;
	}

	cJSON_Delete(root);
	return 0;
}

int cps_rpt_cache_path(char *out, size_t out_sz)
{
	const char *xdg;
	const char *home;

	if (!out || out_sz < 16)
		return -1;
	xdg = getenv("XDG_DATA_HOME");
	if (xdg && xdg[0]) {
		snprintf(out, out_sz, "%s/codeplug-studio/repeaters-hearham.json", xdg);
		return 0;
	}
	home = getenv("HOME");
	if (!home || !home[0])
		return -1;
	snprintf(out, out_sz, "%s/.local/share/codeplug-studio/repeaters-hearham.json",
		 home);
	return 0;
}

long cps_rpt_cache_age_sec(const char *path)
{
	struct stat st;
	time_t now;

	if (!path || !path[0] || stat(path, &st) != 0 || !S_ISREG(st.st_mode))
		return -1;
	now = time(NULL);
	if (now < st.st_mtime)
		return 0;
	return (long)(now - st.st_mtime);
}

static void rpt_http_progress(unsigned long done, unsigned long total, const char *msg,
			      void *ud)
{
	struct {
		cps_progress_fn cb;
		void *ud;
	} *ctx = ud;
	if (ctx && ctx->cb)
		ctx->cb(done, total, msg, ctx->ud);
}

int cps_rpt_fetch(const char *dest_path, cps_progress_fn cb, void *ud)
{
	struct {
		cps_progress_fn cb;
		void *ud;
	} ctx = { .cb = cb, .ud = ud };

	return cps_http_download(CPS_HEARHAM_URL, dest_path, rpt_http_progress, &ctx);
}

int cps_rpt_ensure(char *path_out, size_t path_out_sz, int force, long max_age_sec,
		   cps_progress_fn cb, void *ud)
{
	long age;
	long max_age = max_age_sec >= 0 ? max_age_sec : CPS_RPT_CACHE_MAX_AGE_SEC;

	if (cps_rpt_cache_path(path_out, path_out_sz) != 0)
		return -1;
	age = cps_rpt_cache_age_sec(path_out);
	if (!force && age >= 0 && age <= max_age) {
		fprintf(stderr, "repeaters: using cached %s (age %ldh)\n", path_out,
			age / 3600L);
		return 0;
	}
	fprintf(stderr, "repeaters: downloading %s → %s\n", CPS_HEARHAM_URL, path_out);
	return cps_rpt_fetch(path_out, cb, ud);
}

static int cmp_dist(const void *a, const void *b)
{
	const struct cps_repeater *x = a, *y = b;
	if (x->dist_km < y->dist_km)
		return -1;
	if (x->dist_km > y->dist_km)
		return 1;
	return 0;
}

int cps_rpt_filter(const struct cps_repeater_db *src, struct cps_repeater_db *dst,
		   const struct cps_repeater_query *q)
{
	size_t i;
	uint32_t bands, modes;

	if (!src || !dst || !q)
		return -1;
	cps_rpt_free(dst);
	cps_rpt_init(dst);

	bands = q->bands ? q->bands : CPS_RPT_BAND_HAM;
	modes = q->modes ? q->modes : CPS_RPT_MODE_ALL;

	for (i = 0; i < src->count; i++) {
		struct cps_repeater r = src->items[i];
		uint32_t band;
		int keep = 0;

		if (q->operational_only && !r.operational)
			continue;
		band = cps_rpt_band_for_hz(r.rx_hz);
		if (!band || (band & bands) == 0)
			continue;
		if ((modes & CPS_RPT_MODE_FM) && r.is_fm)
			keep = 1;
		if ((modes & CPS_RPT_MODE_DMR) && r.is_dmr)
			keep = 1;
		if (!keep)
			continue;

		r.dist_km = cps_rpt_haversine_km(q->lat, q->lon, r.lat, r.lon);
		if (q->radius_km > 0.0 && r.dist_km > q->radius_km)
			continue;

		if (ensure_cap(dst, dst->count + 1) != 0)
			return -1;
		dst->items[dst->count++] = r;
	}

	if (dst->count > 1)
		qsort(dst->items, dst->count, sizeof(dst->items[0]), cmp_dist);
	return 0;
}

#define CPS_RPT_MAX_CH 4096

static int backend_is(const struct cps_backend *b, const char *id)
{
	return b && b->id && strcmp(b->id, id) == 0;
}

static void fill_channel_defaults(struct cps_session *s, struct cps_channel *ch,
				  const struct cps_repeater *r)
{
	const struct cps_backend *b = s->backend;
	int want_dmr = r->is_dmr && (b->capabilities & CPS_CAP_CHANNELS_DMR);

	snprintf(ch->name, sizeof(ch->name), "%s", r->callsign);
	if (r->city[0] && strlen(ch->name) + 4 < sizeof(ch->name)) {
		/* Keep callsign primary; optional short city hint if room. */
		char hint[16];
		size_t i;
		for (i = 0; r->city[i] && r->city[i] != ',' && i + 1 < sizeof(hint); i++)
			hint[i] = r->city[i];
		hint[i] = '\0';
		if (hint[0] && strlen(ch->name) + strlen(hint) + 2 < sizeof(ch->name)) {
			size_t n = strlen(ch->name);
			snprintf(ch->name + n, sizeof(ch->name) - n, " %s", hint);
		}
	}

	ch->rx_hz = r->rx_hz;
	ch->tx_hz = r->tx_hz ? r->tx_hz : r->rx_hz;
	ch->rx_tone = r->rx_tone;
	ch->tx_tone = r->tx_tone;
	ch->empty = 0;
	ch->timeslot = 1;
	ch->color_code = r->color_code;
	ch->rx_only = 0;

	if (backend_is(b, "anytone") || backend_is(b, "tyt") ||
	    backend_is(b, "opengd77") || backend_is(b, "radiofoundry") ||
	    backend_is(b, "radioddity") || backend_is(b, "dm32uv") ||
	    backend_is(b, "gd73") || backend_is(b, "dr1801uv")) {
		/* 0 = analog / FM-style on most DMR CPS maps; DMR often 1 or similar.
		 * Use existing GTK defaults: AnyTone/TYT analog = 0. */
		ch->modulation = want_dmr ? 1 : 0;
		ch->tx_power = 2;
		ch->bandwidth = 0;
	} else if (backend_is(b, "openrtx")) {
		ch->modulation = want_dmr ? 2 : 1; /* FM=1; DMR if supported */
		ch->tx_power = 1;
	} else {
		/* nicFW and others */
		ch->modulation = 1;
		ch->tx_power = 75;
		ch->bandwidth = 1;
	}
}

int cps_rpt_import_channels(struct cps_session *s, const struct cps_repeater *items,
			    size_t n, size_t *skipped_out)
{
	struct cps_channel *existing = NULL;
	unsigned char *used = NULL;
	int nexist, i;
	size_t imported = 0, skipped = 0;
	int next_slot = 1;

	if (skipped_out)
		*skipped_out = 0;
	if (!s || !s->backend || !s->backend->list_channels || !s->backend->put_channel ||
	    !items || n == 0)
		return -1;

	existing = calloc(CPS_RPT_MAX_CH, sizeof(*existing));
	used = calloc(CPS_RPT_MAX_CH + 1, 1);
	if (!existing || !used) {
		free(existing);
		free(used);
		return -1;
	}

	nexist = s->backend->list_channels(s, existing, CPS_RPT_MAX_CH);
	if (nexist < 0)
		nexist = 0;
	for (i = 0; i < nexist; i++) {
		if (existing[i].number >= 1 && existing[i].number <= CPS_RPT_MAX_CH)
			used[existing[i].number] = 1;
	}

	for (i = 0; (size_t)i < n; i++) {
		int j, found = 0;
		struct cps_channel ch;

		for (j = 0; j < nexist; j++) {
			if (existing[j].empty)
				continue;
			if (existing[j].rx_hz == items[i].rx_hz &&
			    existing[j].tx_hz == items[i].tx_hz) {
				found = 1;
				break;
			}
		}
		if (found) {
			skipped++;
			continue;
		}

		while (next_slot <= CPS_RPT_MAX_CH && used[next_slot])
			next_slot++;
		if (next_slot > CPS_RPT_MAX_CH)
			break;

		memset(&ch, 0, sizeof(ch));
		ch.number = next_slot;
		fill_channel_defaults(s, &ch, &items[i]);
		if (s->backend->put_channel(s, &ch) != 0)
			break;
		used[next_slot] = 1;
		imported++;
		next_slot++;
	}

	free(existing);
	free(used);
	if (skipped_out)
		*skipped_out = skipped;
	fprintf(stderr, "repeaters: imported %zu channels (%zu skipped duplicates)\n",
		imported, skipped);
	return (int)imported;
}
