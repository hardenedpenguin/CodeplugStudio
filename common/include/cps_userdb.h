/* RadioID.net-style DMR user database (callsign lookup). */
#ifndef CPS_USERDB_H
#define CPS_USERDB_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct cps_user {
	uint32_t id;
	char call[16];
	char name[32]; /* fname (and optional surname), truncated for radio */
	char city[32];
	char state[32];
	char country[32];
};

struct cps_userdb {
	struct cps_user *users;
	size_t count;
	size_t cap;
};

void cps_userdb_init(struct cps_userdb *db);
void cps_userdb_free(struct cps_userdb *db);

/* Load radioid.net users.json ({ "users": [ { id, callsign, fname, … } ] }). */
int cps_userdb_load_json(struct cps_userdb *db, const char *path);

/* Sort ascending by DMR ID (required by AnyTone index). */
void cps_userdb_sort_by_id(struct cps_userdb *db);

/* Sort by qdmr-style distance to near_id (prefix-preserving). */
void cps_userdb_sort_near(struct cps_userdb *db, uint32_t near_id);

/* Keep at most n entries (0 = no change). Call after sorting. */
void cps_userdb_truncate(struct cps_userdb *db, size_t n);

/*
 * Keep entries whose country matches filter (case-insensitive).
 * Exact match, or substring; common aliases (usa→United States, uk→United
 * Kingdom, …) are expanded. Empty/NULL filter = no-op. Returns kept count.
 */
size_t cps_userdb_filter_country(struct cps_userdb *db, const char *country);

struct cps_userdb_prep_stats {
	size_t loaded;
	size_t after_country;
	size_t writing;
	size_t capacity;
};

/*
 * Country filter → near-sort (optional) → clip to min(limit, device_max) →
 * sort by ID. Returns 0 with db ready to encode, or -1 if empty after filter.
 * limit 0 means device_max. Logs clip warning to stderr when truncated.
 */
int cps_userdb_prepare_write(struct cps_userdb *db, const char *country,
			     size_t limit, uint32_t near_id, size_t device_max,
			     const char *model_label,
			     struct cps_userdb_prep_stats *stats);

/* Official radioid.net DMR user export. */
#define CPS_RADIOID_USERS_URL "https://database.radioid.net/static/users.json"

/* Default cache freshness before auto-refresh (7 days). */
#define CPS_USERDB_CACHE_MAX_AGE_SEC (7L * 24L * 3600L)

typedef void (*cps_userdb_fetch_progress_fn)(unsigned long done, unsigned long total,
					    const char *msg, void *ud);

/* XDG data path: $XDG_DATA_HOME/codeplug-studio/users.json (or ~/.local/share/…). */
int cps_userdb_cache_path(char *out, size_t out_sz);

/* Seconds since mtime, or -1 if missing/unreadable. */
long cps_userdb_cache_age_sec(const char *path);

/*
 * Download CPS_RADIOID_USERS_URL to dest_path (atomic .tmp + rename).
 * Creates parent directories. Returns 0 on success.
 */
int cps_userdb_fetch(const char *dest_path, cps_userdb_fetch_progress_fn cb,
		     void *ud);

/*
 * Ensure cache file exists and is fresh enough.
 * force != 0 → always re-download. max_age_sec < 0 → use CPS_USERDB_CACHE_MAX_AGE_SEC.
 * On success, path_out holds the cache path. Returns 0 on success.
 */
int cps_userdb_ensure(char *path_out, size_t path_out_sz, int force,
		      long max_age_sec, cps_userdb_fetch_progress_fn cb, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* CPS_USERDB_H */
