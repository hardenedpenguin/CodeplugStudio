#define _DEFAULT_SOURCE

#include "cps_talkgroups.h"
#include "cps_http.h"

#include "cJSON.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

void cps_tg_init(struct cps_talkgroup_db *db)
{
	if (!db)
		return;
	memset(db, 0, sizeof(*db));
}

void cps_tg_free(struct cps_talkgroup_db *db)
{
	if (!db)
		return;
	free(db->items);
	memset(db, 0, sizeof(*db));
}

static int ensure_cap(struct cps_talkgroup_db *db, size_t need)
{
	struct cps_talkgroup *n;
	size_t cap;

	if (db->cap >= need)
		return 0;
	cap = db->cap ? db->cap : 256;
	while (cap < need)
		cap *= 2;
	n = realloc(db->items, cap * sizeof(*n));
	if (!n)
		return -1;
	db->items = n;
	db->cap = cap;
	return 0;
}

static int cmp_tg(const void *a, const void *b)
{
	const struct cps_talkgroup *x = a, *y = b;
	if (x->id < y->id)
		return -1;
	if (x->id > y->id)
		return 1;
	return 0;
}

static void sort_db(struct cps_talkgroup_db *db)
{
	if (db && db->count > 1)
		qsort(db->items, db->count, sizeof(db->items[0]), cmp_tg);
}

int cps_tg_load_json(struct cps_talkgroup_db *db, const char *path)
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
	if (!root || !cJSON_IsObject(root)) {
		cJSON_Delete(root);
		return -1;
	}

	cps_tg_free(db);
	cps_tg_init(db);
	cJSON_ArrayForEach(it, root)
	{
		struct cps_talkgroup tg;
		const char *key = it->string;
		const char *name;

		if (!key || !cJSON_IsString(it) || !it->valuestring)
			continue;
		memset(&tg, 0, sizeof(tg));
		tg.id = (uint32_t)strtoul(key, NULL, 10);
		if (tg.id == 0)
			continue;
		name = it->valuestring;
		snprintf(tg.name, sizeof(tg.name), "%s", name);
		if (ensure_cap(db, db->count + 1) != 0) {
			cJSON_Delete(root);
			cps_tg_free(db);
			return -1;
		}
		db->items[db->count++] = tg;
	}
	cJSON_Delete(root);
	sort_db(db);
	return db->count > 0 ? 0 : -1;
}

static void trim(char *s)
{
	size_t n, i = 0, j;
	if (!s)
		return;
	n = strlen(s);
	while (i < n && isspace((unsigned char)s[i]))
		i++;
	j = n;
	while (j > i && isspace((unsigned char)s[j - 1]))
		j--;
	if (i > 0 || j < n) {
		memmove(s, s + i, j - i);
		s[j - i] = '\0';
	}
	/* strip surrounding quotes */
	n = strlen(s);
	if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') ||
		       (s[0] == '\'' && s[n - 1] == '\''))) {
		memmove(s, s + 1, n - 2);
		s[n - 2] = '\0';
	}
}

static int parse_csv_line(char *line, uint32_t *id, char *name, size_t name_sz)
{
	char *comma, *a, *b;
	char *end = NULL;
	unsigned long v;

	trim(line);
	if (!line[0] || line[0] == '#')
		return 0;
	comma = strchr(line, ',');
	if (!comma)
		return 0;
	*comma = '\0';
	a = line;
	b = comma + 1;
	trim(a);
	trim(b);
	if (!a[0] || !b[0])
		return 0;

	/* id,name */
	v = strtoul(a, &end, 10);
	if (end && !*end && v > 0) {
		*id = (uint32_t)v;
		snprintf(name, name_sz, "%.31s", b);
		return 1;
	}
	/* name,id */
	v = strtoul(b, &end, 10);
	if (end && !*end && v > 0) {
		*id = (uint32_t)v;
		snprintf(name, name_sz, "%.31s", a);
		return 1;
	}
	return 0;
}

int cps_tg_load_csv(struct cps_talkgroup_db *db, const char *path)
{
	FILE *f;
	char line[512];

	if (!db || !path)
		return -1;
	f = fopen(path, "rb");
	if (!f)
		return -1;

	cps_tg_free(db);
	cps_tg_init(db);

	while (fgets(line, sizeof(line), f)) {
		struct cps_talkgroup tg;
		uint32_t id = 0;
		char name[32];

		name[0] = '\0';
		if (!parse_csv_line(line, &id, name, sizeof(name)))
			continue;
		/* Skip header-ish rows */
		if (strcasecmp(name, "name") == 0 || strcasecmp(name, "talkgroup") == 0)
			continue;
		memset(&tg, 0, sizeof(tg));
		tg.id = id;
		snprintf(tg.name, sizeof(tg.name), "%s", name);
		if (ensure_cap(db, db->count + 1) != 0) {
			fclose(f);
			cps_tg_free(db);
			return -1;
		}
		db->items[db->count++] = tg;
	}
	fclose(f);
	sort_db(db);
	return db->count > 0 ? 0 : -1;
}

int cps_tg_load_file(struct cps_talkgroup_db *db, const char *path)
{
	size_t n;
	FILE *f;
	int c;

	if (!path)
		return -1;
	n = strlen(path);
	if (n >= 5 && strcasecmp(path + n - 5, ".json") == 0)
		return cps_tg_load_json(db, path);
	if (n >= 4 && strcasecmp(path + n - 4, ".csv") == 0)
		return cps_tg_load_csv(db, path);

	f = fopen(path, "rb");
	if (!f)
		return -1;
	c = fgetc(f);
	fclose(f);
	if (c == '{')
		return cps_tg_load_json(db, path);
	return cps_tg_load_csv(db, path);
}

int cps_tg_cache_path(char *out, size_t out_sz)
{
	const char *xdg;
	const char *home;

	if (!out || out_sz < 16)
		return -1;
	xdg = getenv("XDG_DATA_HOME");
	if (xdg && xdg[0]) {
		snprintf(out, out_sz, "%s/codeplug-studio/talkgroups.json", xdg);
		return 0;
	}
	home = getenv("HOME");
	if (!home || !home[0])
		return -1;
	snprintf(out, out_sz, "%s/.local/share/codeplug-studio/talkgroups.json", home);
	return 0;
}

long cps_tg_cache_age_sec(const char *path)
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

static void tg_http_progress(unsigned long done, unsigned long total, const char *msg,
			     void *ud)
{
	struct {
		cps_progress_fn cb;
		void *ud;
	} *ctx = ud;
	if (ctx && ctx->cb)
		ctx->cb(done, total, msg, ctx->ud);
}

int cps_tg_fetch(const char *dest_path, cps_progress_fn cb, void *ud)
{
	struct {
		cps_progress_fn cb;
		void *ud;
	} ctx = { .cb = cb, .ud = ud };

	return cps_http_download(CPS_BM_TALKGROUPS_URL, dest_path, tg_http_progress, &ctx);
}

int cps_tg_ensure(char *path_out, size_t path_out_sz, int force, long max_age_sec,
		  cps_progress_fn cb, void *ud)
{
	long age;
	long max_age = max_age_sec >= 0 ? max_age_sec : CPS_TG_CACHE_MAX_AGE_SEC;

	if (cps_tg_cache_path(path_out, path_out_sz) != 0)
		return -1;
	age = cps_tg_cache_age_sec(path_out);
	if (!force && age >= 0 && age <= max_age) {
		fprintf(stderr, "talkgroups: using cached %s (age %ldh)\n", path_out,
			age / 3600L);
		return 0;
	}
	fprintf(stderr, "talkgroups: downloading %s → %s\n", CPS_BM_TALKGROUPS_URL,
		path_out);
	return cps_tg_fetch(path_out, cb, ud);
}

#define CPS_TG_MAX_SLOTS 10000

int cps_tg_import_contacts(struct cps_session *s, const struct cps_talkgroup_db *db,
			   size_t limit)
{
	struct cps_contact *existing = NULL;
	unsigned char *used = NULL;
	int nexist, i;
	size_t imported = 0, want;
	int next_slot = 1;

	if (!s || !s->backend || !s->backend->list_contacts || !s->backend->put_contact ||
	    !db || !db->items || db->count == 0)
		return -1;

	existing = calloc(CPS_TG_MAX_SLOTS, sizeof(*existing));
	used = calloc(CPS_TG_MAX_SLOTS + 1, 1);
	if (!existing || !used) {
		free(existing);
		free(used);
		return -1;
	}

	nexist = s->backend->list_contacts(s, existing, CPS_TG_MAX_SLOTS);
	if (nexist < 0)
		nexist = 0;
	for (i = 0; i < nexist; i++) {
		if (existing[i].number >= 1 && existing[i].number <= CPS_TG_MAX_SLOTS)
			used[existing[i].number] = 1;
	}

	want = db->count;
	if (limit && limit < want)
		want = limit;

	for (i = 0; (size_t)i < want; i++) {
		int j, found = 0;
		struct cps_contact c;

		for (j = 0; j < nexist; j++) {
			if (existing[j].id == db->items[i].id) {
				found = 1;
				break;
			}
		}
		if (found)
			continue;

		while (next_slot <= CPS_TG_MAX_SLOTS && used[next_slot])
			next_slot++;
		if (next_slot > CPS_TG_MAX_SLOTS)
			break;

		memset(&c, 0, sizeof(c));
		c.number = next_slot;
		c.id = db->items[i].id;
		c.type = 1; /* group */
		snprintf(c.name, sizeof(c.name), "%s", db->items[i].name);
		if (s->backend->put_contact(s, &c) != 0)
			break;
		used[next_slot] = 1;
		imported++;
		next_slot++;
	}

	free(existing);
	free(used);
	fprintf(stderr, "talkgroups: imported %zu new group contacts (from %zu)\n",
		imported, want);
	return (int)imported;
}
