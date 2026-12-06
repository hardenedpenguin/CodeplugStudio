#ifndef DM32UV_CALLSIGNDB_H
#define DM32UV_CALLSIGNDB_H

#include "cps_userdb.h"
#include "protocol.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct dm_csdb {
	uint8_t *data; /* n_blocks contiguous DM_BLOCK regions */
	int n_blocks;
	uint32_t base; /* 0x278000 */
};

#define DM_CSDB_MAX_ENTRIES 50000u

size_t dm_callsigndb_max_entries(void);

int dm_callsigndb_encode(struct dm_csdb *out, const struct cps_user *users,
			 size_t nusers);
void dm_callsigndb_free(struct dm_csdb *db);

#ifdef __cplusplus
}
#endif

#endif /* DM32UV_CALLSIGNDB_H */
