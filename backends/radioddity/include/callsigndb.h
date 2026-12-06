#ifndef RADIODDITY_CALLSIGNDB_H
#define RADIODDITY_CALLSIGNDB_H

#include "cps_userdb.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct rd_csdb {
	uint8_t *data;
	size_t size; /* 32-byte aligned */
};

#define RD_CSDB_MAX_ENTRIES 10920u

size_t rd_callsigndb_max_entries(void);

int rd_callsigndb_encode(struct rd_csdb *out, const struct cps_user *users,
			 size_t nusers);
void rd_callsigndb_free(struct rd_csdb *db);

#ifdef __cplusplus
}
#endif

#endif /* RADIODDITY_CALLSIGNDB_H */
