#include "callsigndb.h"

#include "protocol.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* qdmr TyTCallsignDB layout. */
#define TYT_CSDB_ADDR 0x00200000u
#define TYT_CSDB_MAX 122197u
#define TYT_CSDB_NUM_INDEX 4096u
#define TYT_CSDB_INDEX_ENTRY 4u
#define TYT_CSDB_ENTRY_SIZE 0x78u
#define TYT_CSDB_ENTRIES_OFF 0x4003u /* 3 + 4096*4 */

static size_t align_up(size_t n, size_t block)
{
	return (n + block - 1u) / block * block;
}

static void write_ascii_pad0(uint8_t *p, size_t n, const char *s)
{
	size_t i = 0;

	memset(p, 0, n);
	if (!s)
		return;
	for (; s[i] && i < n; i++)
		p[i] = (uint8_t)s[i];
}

static void set_index_entry(uint8_t *slot, unsigned id, unsigned index)
{
	slot[0] = (uint8_t)(id >> 16);
	slot[1] = (uint8_t)(((id >> 8) & 0xf0u) | ((index >> 16) & 0x0fu));
	slot[2] = (uint8_t)(index >> 8);
	slot[3] = (uint8_t)index;
}

static void append_field(char *dst, size_t dst_sz, size_t *n, const char *sep,
			 const char *field)
{
	size_t fl, sl;

	if (!field || !field[0] || !dst || !n || *n >= dst_sz - 1)
		return;
	sl = sep ? strlen(sep) : 0;
	fl = strlen(field);
	if (*n + sl + fl >= dst_sz) {
		if (*n + sl >= dst_sz - 1)
			return;
		fl = dst_sz - 1 - *n - sl;
	}
	if (sl) {
		memcpy(dst + *n, sep, sl);
		*n += sl;
	}
	memcpy(dst + *n, field, fl);
	*n += fl;
	dst[*n] = '\0';
}

static void encode_entry(uint8_t *raw, const struct cps_user *u)
{
	char name[128];
	size_t n = 0;

	memset(raw, 0xff, TYT_CSDB_ENTRY_SIZE);
	tyt_put_u32_le(raw, u->id);
	raw[3] = 0xff;
	write_ascii_pad0(raw + 4, 16, u->call);

	/* name + city + state + country into 100-byte ASCII field (qdmr). */
	name[0] = '\0';
	append_field(name, sizeof(name), &n, NULL, u->name);
	append_field(name, sizeof(name), &n, ", ", u->city);
	append_field(name, sizeof(name), &n, ", ", u->state);
	append_field(name, sizeof(name), &n, ", ", u->country);
	write_ascii_pad0(raw + 0x14, 100, name);
}

size_t tyt_callsigndb_max_entries(const char *radio_id)
{
	/* MD-380/390 have no callsign DB (qdmr returns nullptr). */
	if (!radio_id || !radio_id[0])
		return TYT_CSDB_MAX;
	if (strcmp(radio_id, "DR780") == 0 || strcmp(radio_id, "MD390") == 0)
		return 0;
	return TYT_CSDB_MAX;
}

int tyt_callsigndb_encode(struct tyt_csdb *out, const struct cps_user *users,
			  size_t nusers)
{
	size_t n, need, i;
	unsigned idx_slot = 0;
	unsigned cidh;
	uint8_t *buf;

	if (!out || (!users && nusers))
		return -1;
	memset(out, 0, sizeof(*out));

	n = nusers;
	if (n > TYT_CSDB_MAX)
		n = TYT_CSDB_MAX;
	if (n == 0)
		return -1;

	need = align_up(TYT_CSDB_ENTRIES_OFF + TYT_CSDB_ENTRY_SIZE * n, TYT_BLOCK);
	buf = malloc(need);
	if (!buf)
		return -1;
	memset(buf, 0xff, need);

	/* Count (24-bit BE) at +0. */
	buf[0] = (uint8_t)((n >> 16) & 0xff);
	buf[1] = (uint8_t)((n >> 8) & 0xff);
	buf[2] = (uint8_t)(n & 0xff);

	/* First index entry: id → entry index 1. */
	set_index_entry(buf + 3, users[0].id, 1);
	idx_slot = 1;
	cidh = users[0].id >> 12;

	for (i = 0; i < n; i++) {
		encode_entry(buf + TYT_CSDB_ENTRIES_OFF + i * TYT_CSDB_ENTRY_SIZE,
			     &users[i]);
		{
			unsigned idh = users[i].id >> 12;

			if (idh != cidh && idx_slot < TYT_CSDB_NUM_INDEX) {
				set_index_entry(buf + 3 + idx_slot * TYT_CSDB_INDEX_ENTRY,
						users[i].id, (unsigned)(i + 1));
				idx_slot++;
				cidh = idh;
			}
		}
	}

	out->data = buf;
	out->size = need;
	out->addr = TYT_CSDB_ADDR;
	return 0;
}

void tyt_callsigndb_free(struct tyt_csdb *db)
{
	if (!db)
		return;
	free(db->data);
	memset(db, 0, sizeof(*db));
}
