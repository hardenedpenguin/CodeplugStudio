#ifndef TYT_CALLSIGNDB_H
#define TYT_CALLSIGNDB_H

#include "cps_userdb.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct tyt_csdb {
	uint8_t *data;
	size_t size; /* TYT_BLOCK-aligned */
	uint32_t addr; /* 0x00200000 */
};

/* Max entries TyT UV380-family callsign DB holds (0 if model unsupported). */
size_t tyt_callsigndb_max_entries(const char *radio_id);

/* Encode users (must be sorted by ID) into a DFU-aligned blob. */
int tyt_callsigndb_encode(struct tyt_csdb *out, const struct cps_user *users,
			  size_t nusers);
void tyt_callsigndb_free(struct tyt_csdb *db);

#ifdef __cplusplus
}
#endif

#endif /* TYT_CALLSIGNDB_H */
