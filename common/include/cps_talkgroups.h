/* BrandMeister / CSV talkgroup lists → DMR group contacts. */
#ifndef CPS_TALKGROUPS_H
#define CPS_TALKGROUPS_H

#include "cps_backend.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CPS_BM_TALKGROUPS_URL "https://api.brandmeister.network/v2/talkgroup/"
#define CPS_TG_CACHE_MAX_AGE_SEC (30L * 24L * 3600L)

struct cps_talkgroup {
	uint32_t id;
	char name[32];
};

struct cps_talkgroup_db {
	struct cps_talkgroup *items;
	size_t count;
	size_t cap;
};

void cps_tg_init(struct cps_talkgroup_db *db);
void cps_tg_free(struct cps_talkgroup_db *db);

/* BrandMeister object JSON: { "91": "World-wide", … }. */
int cps_tg_load_json(struct cps_talkgroup_db *db, const char *path);

/* CSV: id,name or name,id (header optional). */
int cps_tg_load_csv(struct cps_talkgroup_db *db, const char *path);

/* Autodetect .json vs .csv by extension / content. */
int cps_tg_load_file(struct cps_talkgroup_db *db, const char *path);

int cps_tg_cache_path(char *out, size_t out_sz);
long cps_tg_cache_age_sec(const char *path);

int cps_tg_fetch(const char *dest_path, cps_progress_fn cb, void *ud);
int cps_tg_ensure(char *path_out, size_t path_out_sz, int force, long max_age_sec,
		  cps_progress_fn cb, void *ud);

/*
 * Import talkgroups as type=group contacts.
 * Skips IDs already present. Fills free slots (1-based).
 * limit 0 = all. Returns number imported, or -1 on hard failure.
 */
int cps_tg_import_contacts(struct cps_session *s, const struct cps_talkgroup_db *db,
			   size_t limit);

#ifdef __cplusplus
}
#endif

#endif /* CPS_TALKGROUPS_H */
