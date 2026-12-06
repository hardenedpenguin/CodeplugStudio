#include "callsigndb.h"

#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* qdmr DM32UVCallsignDB. */
#define DM_CSDB_BASE 0x278000u
#define DM_CSDB_HDR 0x10u
#define DM_CSDB_ENTRY 0x5cu
#define DM_CSDB_PER_BLOCK 44u

#define OFF_NAME 0x00u
#define OFF_ID 0x10u
#define OFF_CALL 0x14u
#define OFF_CITY 0x1cu
#define OFF_PROV 0x2cu
#define OFF_COUNTRY 0x3cu
#define OFF_REMARK 0x4cu

static void write_ascii_pad(uint8_t *p, size_t n, const char *s, uint8_t pad)
{
	size_t i = 0;

	memset(p, pad, n);
	if (!s)
		return;
	for (; s[i] && i < n; i++)
		p[i] = (uint8_t)s[i];
}

static void encode_entry(uint8_t *raw, const struct cps_user *u)
{
	memset(raw, 0xff, DM_CSDB_ENTRY);
	write_ascii_pad(raw + OFF_NAME, 16, u->name, 0x00);
	dm_put_u32_le(raw + OFF_ID, u->id);
	write_ascii_pad(raw + OFF_CALL, 8, u->call, 0xff);
	write_ascii_pad(raw + OFF_CITY, 16, u->city, 0xff);
	write_ascii_pad(raw + OFF_PROV, 16, u->state, 0xff);
	write_ascii_pad(raw + OFF_COUNTRY, 16, u->country, 0xff);
	write_ascii_pad(raw + OFF_REMARK, 16, "", 0xff);
}

size_t dm_callsigndb_max_entries(void)
{
	return DM_CSDB_MAX_ENTRIES;
}

int dm_callsigndb_encode(struct dm_csdb *out, const struct cps_user *users,
			 size_t nusers)
{
	size_t n, blocks, i;
	uint8_t *buf;

	if (!out || (!users && nusers))
		return -1;
	memset(out, 0, sizeof(*out));

	n = nusers;
	if (n > DM_CSDB_MAX_ENTRIES)
		n = DM_CSDB_MAX_ENTRIES;
	if (n == 0)
		return -1;

	blocks = (n + DM_CSDB_PER_BLOCK - 1u) / DM_CSDB_PER_BLOCK;
	buf = malloc(blocks * DM_BLOCK);
	if (!buf)
		return -1;
	memset(buf, 0xff, blocks * DM_BLOCK);

	/* Header in block 0. */
	memset(buf, 0, DM_CSDB_HDR);
	dm_put_u32_le(buf, (uint32_t)n);

	for (i = 0; i < n; i++) {
		size_t block = i / DM_CSDB_PER_BLOCK;
		size_t within = i % DM_CSDB_PER_BLOCK;
		uint8_t *base = buf + block * DM_BLOCK;
		uint8_t *ent = (block == 0)
				       ? base + DM_CSDB_HDR + within * DM_CSDB_ENTRY
				       : base + within * DM_CSDB_ENTRY;

		encode_entry(ent, &users[i]);
	}

	out->data = buf;
	out->n_blocks = (int)blocks;
	out->base = DM_CSDB_BASE;
	return 0;
}

void dm_callsigndb_free(struct dm_csdb *db)
{
	if (!db)
		return;
	free(db->data);
	memset(db, 0, sizeof(*db));
}
