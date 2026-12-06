/* Hearham repeater directory → radio channels. */
#ifndef CPS_REPEATERS_H
#define CPS_REPEATERS_H

#include "cps_backend.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CPS_HEARHAM_URL "https://hearham.com/api/repeaters/v1"
#define CPS_RPT_CACHE_MAX_AGE_SEC (7L * 24L * 3600L)
#define CPS_RPT_MI_TO_KM 1.609344
#define CPS_RPT_KM_TO_MI (1.0 / CPS_RPT_MI_TO_KM)

/* Band bit flags for filters. */
#define CPS_RPT_BAND_2M (1u << 0)
#define CPS_RPT_BAND_70CM (1u << 1)
#define CPS_RPT_BAND_125CM (1u << 2)
#define CPS_RPT_BAND_6M (1u << 3)
#define CPS_RPT_BAND_GMRS (1u << 4)
#define CPS_RPT_BAND_HAM                                                              \
	(CPS_RPT_BAND_2M | CPS_RPT_BAND_70CM | CPS_RPT_BAND_125CM | CPS_RPT_BAND_6M)
#define CPS_RPT_BAND_ALL (CPS_RPT_BAND_HAM | CPS_RPT_BAND_GMRS)

#define CPS_RPT_MODE_FM (1u << 0)
#define CPS_RPT_MODE_DMR (1u << 1)
#define CPS_RPT_MODE_ALL (CPS_RPT_MODE_FM | CPS_RPT_MODE_DMR)

struct cps_repeater {
	char callsign[16];
	char city[48];
	char mode[24];
	uint32_t rx_hz;
	uint32_t tx_hz;
	uint16_t tx_tone; /* encode (uplink) */
	uint16_t rx_tone; /* decode (downlink) */
	uint8_t color_code;
	uint8_t is_dmr;
	uint8_t is_fm;
	uint8_t operational;
	double lat;
	double lon;
	double dist_km;
};

struct cps_repeater_db {
	struct cps_repeater *items;
	size_t count;
	size_t cap;
};

struct cps_repeater_query {
	double lat;
	double lon;
	double radius_km; /* <=0 → no distance filter */
	uint32_t bands; /* CPS_RPT_BAND_* */
	uint32_t modes; /* CPS_RPT_MODE_* */
	int operational_only; /* 1 = skip off-air */
};

void cps_rpt_init(struct cps_repeater_db *db);
void cps_rpt_free(struct cps_repeater_db *db);

/* Parse Hearham JSON array from path into db (replaces contents). */
int cps_rpt_load_json(struct cps_repeater_db *db, const char *path);

int cps_rpt_cache_path(char *out, size_t out_sz);
long cps_rpt_cache_age_sec(const char *path);
int cps_rpt_fetch(const char *dest_path, cps_progress_fn cb, void *ud);
int cps_rpt_ensure(char *path_out, size_t path_out_sz, int force, long max_age_sec,
		   cps_progress_fn cb, void *ud);

/* Maidenhead 4/6/8-char locator → lat/lon (center of square). Returns 0 on ok. */
int cps_rpt_grid_to_latlon(const char *grid, double *lat_out, double *lon_out);

/*
 * Geocode city (+ optional state) via OpenStreetMap Nominatim → lat/lon.
 * Returns 0 on success, -1 on failure / no results.
 */
int cps_rpt_geocode_city_state(const char *city, const char *state, double *lat_out,
			       double *lon_out);

double cps_rpt_haversine_km(double lat1, double lon1, double lat2, double lon2);

/* Parse CTCSS/DCS / CC# into cps_channel tone / color_code helpers. */
uint16_t cps_rpt_parse_tone(const char *s);
int cps_rpt_parse_color_code(const char *s); /* -1 if not a CC */

uint32_t cps_rpt_band_for_hz(uint32_t hz);

/*
 * Filter src into dst (clears dst first). Sets dist_km from query lat/lon and
 * sorts ascending by distance when radius or origin is set.
 */
int cps_rpt_filter(const struct cps_repeater_db *src, struct cps_repeater_db *dst,
		   const struct cps_repeater_query *q);

/*
 * Import selected repeaters as channels into free slots.
 * Skips duplicate rx/tx. Returns imported count, or -1 on hard failure.
 * skipped_out may be NULL.
 */
int cps_rpt_import_channels(struct cps_session *s, const struct cps_repeater *items,
			    size_t n, size_t *skipped_out);

#ifdef __cplusplus
}
#endif

#endif /* CPS_REPEATERS_H */
