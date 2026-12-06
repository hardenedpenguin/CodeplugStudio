#include "callsigndb.h"

#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* qdmr GD77CallsignDB: header "ID-V001\0" + count LE, then 12-byte entries. */
#define RD_CSDB_HDR 12u
#define RD_CSDB_ENTRY 12u
#define RD_CSDB_BLOCK 32u

static size_t align_up(size_t n, size_t block)
{
	return (n + block - 1u) / block * block;
}

size_t rd_callsigndb_max_entries(void)
{
	return RD_CSDB_MAX_ENTRIES;
}

int rd_callsigndb_encode(struct rd_csdb *out, const struct cps_user *users,
			 size_t nusers)
{
	size_t n, need, i;
	uint8_t *buf;

	if (!out || (!users && nusers))
		return -1;
	memset(out, 0, sizeof(*out));

	n = nusers;
	if (n > RD_CSDB_MAX_ENTRIES)
		n = RD_CSDB_MAX_ENTRIES;
	if (n == 0)
		return -1;

	need = align_up(RD_CSDB_HDR + n * RD_CSDB_ENTRY, RD_CSDB_BLOCK);
	buf = calloc(1, need);
	if (!buf)
		return -1;

	memcpy(buf, "ID-V001", 8);
	rd_put_u32_le(buf + 8, (uint32_t)n);

	for (i = 0; i < n; i++) {
		uint8_t *e = buf + RD_CSDB_HDR + i * RD_CSDB_ENTRY;

		rd_bcd8_le_set(e, users[i].id);
		memset(e + 4, 0, 8);
		if (users[i].call[0]) {
			size_t L = strlen(users[i].call);
			if (L > 7)
				L = 7;
			memcpy(e + 4, users[i].call, L);
		}
	}

	out->data = buf;
	out->size = need;
	return 0;
}

void rd_callsigndb_free(struct rd_csdb *db)
{
	if (!db)
		return;
	free(db->data);
	memset(db, 0, sizeof(*db));
}
