#ifndef OPENGD77_CALLSIGNDB_H
#define OPENGD77_CALLSIGNDB_H

#include "cps_backend.h"
#include "cps_userdb.h"
#include "image.h"
#include "protocol.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ogd_csdb {
	uint8_t *seg0;
	size_t seg0_size;
	uint32_t seg0_addr;
	uint8_t *seg1;
	size_t seg1_size;
	uint32_t seg1_addr; /* 0 if unused */
};

size_t ogd_callsigndb_max_entries(enum ogd_layout layout);

/* Encode users (sorted by ID) for GD77 or UV380 OpenFW layouts. */
int ogd_callsigndb_encode(enum ogd_layout layout, const struct cps_user *users,
			  size_t nusers, struct ogd_csdb *out);
void ogd_callsigndb_free(struct ogd_csdb *db);

/* Write encoded DB to FLASH (CPS begin/end + sector finish). */
int ogd_callsigndb_write(struct ogd_dev *dev, const struct ogd_csdb *csdb,
			 cps_progress_fn cb, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* OPENGD77_CALLSIGNDB_H */
