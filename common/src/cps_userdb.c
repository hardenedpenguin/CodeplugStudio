#define _DEFAULT_SOURCE

#include "cps_userdb.h"
#include "cps_http.h"

#include "cJSON.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

void cps_userdb_init(struct cps_userdb *db)
{
	if (!db)
		return;
	memset(db, 0, sizeof(*db));
}

void cps_userdb_free(struct cps_userdb *db)
{
	if (!db)
		return;
	free(db->users);
	memset(db, 0, sizeof(*db));
}

static void copy_field(char *dst, size_t dst_sz, const cJSON *obj, const char *key)
{
	const cJSON *v;

	if (!dst || dst_sz == 0)
		return;
	dst[0] = '\0';
	v = cJSON_GetObjectItemCaseSensitive(obj, key);
	if (cJSON_IsString(v) && v->valuestring)
		snprintf(dst, dst_sz, "%s", v->valuestring);
}

static int ensure_cap(struct cps_userdb *db, size_t need)
{
	struct cps_user *n;
	size_t cap;

	if (need <= db->cap)
		return 0;
	cap = db->cap ? db->cap : 4096;
	while (cap < need)
		cap *= 2;
	n = realloc(db->users, cap * sizeof(*n));
	if (!n)
		return -1;
	db->users = n;
	db->cap = cap;
	return 0;
}

int cps_userdb_load_json(struct cps_userdb *db, const char *path)
{
	FILE *f;
	long sz;
	char *buf = NULL;
	cJSON *root = NULL, *arr, *item;
	size_t n;

	if (!db || !path)
		return -1;
	cps_userdb_free(db);
	cps_userdb_init(db);

	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0) {
		fclose(f);
		return -1;
	}
	rewind(f);
	buf = malloc((size_t)sz + 1);
	if (!buf) {
		fclose(f);
		return -1;
	}
	if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
		free(buf);
		fclose(f);
		return -1;
	}
	buf[sz] = '\0';
	fclose(f);

	root = cJSON_Parse(buf);
	free(buf);
	if (!root)
		return -1;

	arr = cJSON_GetObjectItemCaseSensitive(root, "users");
	if (!cJSON_IsArray(arr)) {
		cJSON_Delete(root);
		return -1;
	}

	n = (size_t)cJSON_GetArraySize(arr);
	if (ensure_cap(db, n) != 0) {
		cJSON_Delete(root);
		return -1;
	}

	cJSON_ArrayForEach(item, arr)
	{
		struct cps_user *u;
		const cJSON *idj;
		char fname[32], surname[32];

		if (!cJSON_IsObject(item))
			continue;
		idj = cJSON_GetObjectItemCaseSensitive(item, "id");
		if (!cJSON_IsNumber(idj) || idj->valuedouble <= 0)
			continue;

		u = &db->users[db->count];
		memset(u, 0, sizeof(*u));
		u->id = (uint32_t)idj->valuedouble;
		copy_field(u->call, sizeof(u->call), item, "callsign");
		copy_field(fname, sizeof(fname), item, "fname");
		copy_field(surname, sizeof(surname), item, "surname");
		if (fname[0] && surname[0])
			snprintf(u->name, sizeof(u->name), "%s %s", fname, surname);
		else if (fname[0])
			snprintf(u->name, sizeof(u->name), "%s", fname);
		else
			snprintf(u->name, sizeof(u->name), "%s", surname);
		copy_field(u->city, sizeof(u->city), item, "city");
		copy_field(u->state, sizeof(u->state), item, "state");
		copy_field(u->country, sizeof(u->country), item, "country");
		db->count++;
	}

	cJSON_Delete(root);
	return db->count > 0 ? 0 : -1;
}

static int cmp_id(const void *a, const void *b)
{
	const struct cps_user *ua = a, *ub = b;
	if (ua->id < ub->id)
		return -1;
	if (ua->id > ub->id)
		return 1;
	return 0;
}

void cps_userdb_sort_by_id(struct cps_userdb *db)
{
	if (!db || db->count < 2)
		return;
	qsort(db->users, db->count, sizeof(db->users[0]), cmp_id);
}

static unsigned user_distance(uint32_t a, uint32_t b)
{
	int ad, bd;
	double aa = a ? (double)a : 1.0;
	double bb = b ? (double)b : 1.0;

	ad = (int)ceil(log10(aa));
	bd = (int)ceil(log10(bb));
	if (ad > bd) {
		for (int i = 0; i < ad - bd; i++)
			b *= 10u;
	} else if (bd > ad) {
		for (int i = 0; i < bd - ad; i++)
			a *= 10u;
	}
	return a > b ? a - b : b - a;
}

/* Single-threaded CLI/UI only — near_id stashed for qsort. */
static uint32_t g_near_id;

static int cmp_near(const void *a, const void *b)
{
	const struct cps_user *ua = a, *ub = b;
	unsigned da = user_distance(ua->id, g_near_id);
	unsigned db = user_distance(ub->id, g_near_id);
	if (da < db)
		return -1;
	if (da > db)
		return 1;
	return cmp_id(a, b);
}

void cps_userdb_sort_near(struct cps_userdb *db, uint32_t near_id)
{
	if (!db || db->count < 2)
		return;
	g_near_id = near_id;
	qsort(db->users, db->count, sizeof(db->users[0]), cmp_near);
}

void cps_userdb_truncate(struct cps_userdb *db, size_t n)
{
	if (!db || n == 0 || n >= db->count)
		return;
	db->count = n;
}

static int ascii_ieq(const char *a, const char *b)
{
	if (!a || !b)
		return 0;
	while (*a && *b) {
		char ca = *a, cb = *b;
		if (ca >= 'A' && ca <= 'Z')
			ca = (char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z')
			cb = (char)(cb - 'A' + 'a');
		if (ca != cb)
			return 0;
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}

static int ascii_istr(const char *hay, const char *needle)
{
	size_t nlen, i, j;

	if (!hay || !needle || !needle[0])
		return 1;
	nlen = strlen(needle);
	for (i = 0; hay[i]; i++) {
		for (j = 0; j < nlen; j++) {
			char ca = hay[i + j], cb = needle[j];
			if (!ca)
				return 0;
			if (ca >= 'A' && ca <= 'Z')
				ca = (char)(ca - 'A' + 'a');
			if (cb >= 'A' && cb <= 'Z')
				cb = (char)(cb - 'A' + 'a');
			if (ca != cb)
				break;
		}
		if (j == nlen)
			return 1;
	}
	return 0;
}

/* Expand short aliases to radioid.net country strings. */
static const char *country_alias(const char *in)
{
	static const struct {
		const char *alias;
		const char *canonical;
	} map[] = {
		{ "us", "United States" },
		{ "usa", "United States" },
		{ "united states", "United States" },
		{ "uk", "United Kingdom" },
		{ "gb", "United Kingdom" },
		{ "united kingdom", "United Kingdom" },
		{ "de", "Germany" },
		{ "germany", "Germany" },
		{ "ca", "Canada" },
		{ "canada", "Canada" },
		{ "au", "Australia" },
		{ "australia", "Australia" },
		{ "fr", "France" },
		{ "france", "France" },
		{ "it", "Italy" },
		{ "italy", "Italy" },
		{ "es", "Spain" },
		{ "spain", "Spain" },
		{ "nl", "Netherlands" },
		{ "netherlands", "Netherlands" },
		{ "be", "Belgium" },
		{ "belgium", "Belgium" },
		{ "at", "Austria" },
		{ "austria", "Austria" },
		{ "ch", "Switzerland" },
		{ "switzerland", "Switzerland" },
		{ "pl", "Poland" },
		{ "poland", "Poland" },
		{ "jp", "Japan" },
		{ "japan", "Japan" },
		{ "br", "Brazil" },
		{ "brazil", "Brazil" },
		{ "mx", "Mexico" },
		{ "mexico", "Mexico" },
		{ "nz", "New Zealand" },
		{ "new zealand", "New Zealand" },
		{ "ie", "Ireland" },
		{ "ireland", "Ireland" },
		{ "se", "Sweden" },
		{ "sweden", "Sweden" },
		{ "no", "Norway" },
		{ "norway", "Norway" },
		{ "fi", "Finland" },
		{ "finland", "Finland" },
		{ "dk", "Denmark" },
		{ "denmark", "Denmark" },
		{ NULL, NULL },
	};
	size_t i;

	if (!in || !in[0])
		return in;
	for (i = 0; map[i].alias; i++) {
		if (ascii_ieq(in, map[i].alias))
			return map[i].canonical;
	}
	return in;
}

size_t cps_userdb_filter_country(struct cps_userdb *db, const char *country)
{
	const char *want;
	size_t w = 0, i;

	if (!db || !country || !country[0])
		return db ? db->count : 0;

	want = country_alias(country);
	for (i = 0; i < db->count; i++) {
		if (ascii_ieq(db->users[i].country, want) ||
		    ascii_istr(db->users[i].country, want)) {
			if (w != i)
				db->users[w] = db->users[i];
			w++;
		}
	}
	db->count = w;
	return w;
}

int cps_userdb_prepare_write(struct cps_userdb *db, const char *country,
			     size_t limit, uint32_t near_id, size_t device_max,
			     const char *model_label,
			     struct cps_userdb_prep_stats *stats)
{
	struct cps_userdb_prep_stats st = { 0 };
	size_t to_write;

	if (!db || device_max == 0)
		return -1;

	st.loaded = db->count;
	st.capacity = device_max;

	if (country && country[0]) {
		cps_userdb_filter_country(db, country);
		st.after_country = db->count;
		if (db->count == 0) {
			fprintf(stderr,
				"callsign-db: no entries match country '%s' (loaded %zu)\n",
				country, st.loaded);
			if (stats)
				*stats = st;
			return -1;
		}
	} else {
		st.after_country = st.loaded;
	}

	if (near_id)
		cps_userdb_sort_near(db, near_id);
	else
		cps_userdb_sort_by_id(db);

	to_write = db->count;
	if (limit && limit < to_write)
		to_write = limit;
	if (to_write > device_max) {
		fprintf(stderr,
			"callsign-db: selection has %zu entries; %s holds %zu — writing %zu",
			db->count, model_label ? model_label : "radio", device_max,
			device_max);
		if (near_id)
			fprintf(stderr, " (nearest to %u)", near_id);
		fputc('\n', stderr);
		to_write = device_max;
	}
	cps_userdb_truncate(db, to_write);
	cps_userdb_sort_by_id(db);
	st.writing = db->count;

	fprintf(stderr, "callsign-db: %s — loaded %zu",
		model_label ? model_label : "radio", st.loaded);
	if (country && country[0])
		fprintf(stderr, ", country '%s' → %zu", country, st.after_country);
	if (near_id)
		fprintf(stderr, ", near %u", near_id);
	fprintf(stderr, ", writing %zu / capacity %zu\n", st.writing, st.capacity);

	if (stats)
		*stats = st;
	return db->count > 0 ? 0 : -1;
}

int cps_userdb_cache_path(char *out, size_t out_sz)
{
	const char *xdg;
	const char *home;

	if (!out || out_sz < 16)
		return -1;

	xdg = getenv("XDG_DATA_HOME");
	if (xdg && xdg[0]) {
		snprintf(out, out_sz, "%s/codeplug-studio/users.json", xdg);
		return 0;
	}
	home = getenv("HOME");
	if (!home || !home[0])
		return -1;
	snprintf(out, out_sz, "%s/.local/share/codeplug-studio/users.json", home);
	return 0;
}

long cps_userdb_cache_age_sec(const char *path)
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

int cps_userdb_fetch(const char *dest_path, cps_userdb_fetch_progress_fn cb, void *ud)
{
	return cps_http_download(CPS_RADIOID_USERS_URL, dest_path, cb, ud);
}

int cps_userdb_ensure(char *path_out, size_t path_out_sz, int force, long max_age_sec,
		      cps_userdb_fetch_progress_fn cb, void *ud)
{
	long age;
	long max_age = max_age_sec >= 0 ? max_age_sec : CPS_USERDB_CACHE_MAX_AGE_SEC;

	if (cps_userdb_cache_path(path_out, path_out_sz) != 0)
		return -1;

	age = cps_userdb_cache_age_sec(path_out);
	if (!force && age >= 0 && age <= max_age) {
		fprintf(stderr,
			"callsign-db: using cached %s (age %ldh)\n", path_out,
			age / 3600L);
		return 0;
	}

	fprintf(stderr, "callsign-db: downloading %s → %s\n", CPS_RADIOID_USERS_URL,
		path_out);
	return cps_userdb_fetch(path_out, cb, ud);
}
