#include "callsigndb.h"

#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Layout variants (qdmr D868UVCallsignDB / D878UV2CallsignDB). */
enum at_csdb_kind {
	AT_CSDB_NONE = 0,
	AT_CSDB_D868, /* D868UVE, D878UV, D6X2UV — limits@0x044C0000 entries@0x04500000 */
	AT_CSDB_D8782, /* D878UV2, D578UV/Plus, D168UV, D6X2UV2 */
};

#define AT_CSDB_INDEX_BASE 0x04000000u
#define AT_CSDB_BETWEEN_BANKS 0x00040000u
#define AT_CSDB_INDEX_BANK 0x0001f400u
#define AT_CSDB_ENTRY_BANK 0x000186a0u
#define AT_CSDB_INDEX_ENTRY 8u
#define AT_CSDB_LIMITS_SIZE 0x10u

#define AT_CSDB_HDR 6u
#define AT_CSDB_NAME_MAX 16u
#define AT_CSDB_CITY_MAX 15u
#define AT_CSDB_CALL_MAX 8u
#define AT_CSDB_STATE_MAX 16u
#define AT_CSDB_COUNTRY_MAX 16u

struct at_csdb_layout {
	enum at_csdb_kind kind;
	uint32_t limits_addr;
	uint32_t entries_addr;
	size_t max_entries;
};

static size_t strnlen_cap(const char *s, size_t cap)
{
	size_t n = 0;
	if (!s)
		return 0;
	while (n < cap && s[n])
		n++;
	return n;
}

static size_t entry_size(const struct cps_user *u)
{
	return AT_CSDB_HDR + strnlen_cap(u->name, AT_CSDB_NAME_MAX) + 1 +
	       strnlen_cap(u->city, AT_CSDB_CITY_MAX) + 1 +
	       strnlen_cap(u->call, AT_CSDB_CALL_MAX) + 1 +
	       strnlen_cap(u->state, AT_CSDB_STATE_MAX) + 1 +
	       strnlen_cap(u->country, AT_CSDB_COUNTRY_MAX) + 1 + 1; /* empty comment */
}

static size_t pack_str(uint8_t *dst, const char *s, size_t cap)
{
	size_t n = strnlen_cap(s, cap);
	if (n)
		memcpy(dst, s, n);
	dst[n] = 0;
	return n + 1;
}

static size_t encode_entry(uint8_t *raw, const struct cps_user *u)
{
	size_t off = AT_CSDB_HDR;

	memset(raw, 0, 12);
	raw[0] = 0; /* private call */
	at_bcd8_be_set(raw + 1, u->id);
	/* byte 5: ring tone off, friend clear */
	off += pack_str(raw + off, u->name, AT_CSDB_NAME_MAX);
	off += pack_str(raw + off, u->city, AT_CSDB_CITY_MAX);
	off += pack_str(raw + off, u->call, AT_CSDB_CALL_MAX);
	off += pack_str(raw + off, u->state, AT_CSDB_STATE_MAX);
	off += pack_str(raw + off, u->country, AT_CSDB_COUNTRY_MAX);
	raw[off++] = 0; /* comment terminator */
	return off;
}

static void map_set_id(uint8_t *p, uint32_t id, int group)
{
	uint8_t bcd[4];
	uint32_t tmp;

	at_dmr_id_bcd_le_set(bcd, id);
	tmp = at_get_u32_le(bcd);
	tmp = (tmp << 1) | (group ? 1u : 0u);
	at_put_u32_le(p, tmp);
}

static void map_set_index(uint8_t *p, uint32_t idx)
{
	at_put_u32_le(p + 4, idx);
}

static uint32_t align16(uint32_t n)
{
	return (n + 15u) & ~15u;
}

static int model_eq(const char *a, const char *b)
{
	return a && b && strcmp(a, b) == 0;
}

static struct at_csdb_layout layout_for_model(const char *model)
{
	struct at_csdb_layout L = { 0 };

	if (!model || !model[0])
		return L;

	/* D878UV2-family (500k) */
	if (model_eq(model, "D878UV2") || model_eq(model, "D878UVII") ||
	    model_eq(model, "D578UV") || model_eq(model, "D578UV2") ||
	    model_eq(model, "D578UVII") || model_eq(model, "D578UV3") ||
	    model_eq(model, "D578UVIII") || model_eq(model, "D168UV") ||
	    model_eq(model, "D6X2UV2")) {
		L.kind = AT_CSDB_D8782;
		L.limits_addr = 0x04840000u;
		L.entries_addr = 0x05500000u;
		L.max_entries = 500000;
		return L;
	}

	/* D868 / D878UV / D6X2UV (200k) */
	if (model_eq(model, "D868UV") || model_eq(model, "D868UVE") ||
	    model_eq(model, "D878UV") || model_eq(model, "D6X2UV")) {
		L.kind = AT_CSDB_D868;
		L.limits_addr = 0x044C0000u;
		L.entries_addr = 0x04500000u;
		L.max_entries = 200000;
		return L;
	}

	return L;
}

size_t at_callsigndb_max_entries(const char *model)
{
	return layout_for_model(model).max_entries;
}

static uint8_t *seg_ptr(struct at_image *img, uint32_t addr, uint32_t need)
{
	return at_image_find_mut(img, addr, need);
}

int at_callsigndb_encode(struct at_image *img, const char *model,
			 const struct cps_user *users, size_t nusers)
{
	struct at_csdb_layout L = layout_for_model(model);
	size_t n, i;
	size_t db_size = 0, index_size, rem;
	uint32_t entry_offset, index_offset, index_bank, entry_bank;
	uint8_t limits[AT_CSDB_LIMITS_SIZE];
	uint8_t entry_buf[128];

	if (!img || !users || L.kind == AT_CSDB_NONE)
		return -1;

	n = nusers;
	if (n > L.max_entries)
		n = L.max_entries;
	if (n == 0)
		return -1;

	for (i = 0; i < n; i++)
		db_size += entry_size(&users[i]);
	index_size = n * AT_CSDB_INDEX_ENTRY;

	/* Limits */
	memset(limits, 0, sizeof(limits));
	at_put_u32_le(limits + 0, (uint32_t)n);
	at_put_u32_le(limits + 4, L.entries_addr + (uint32_t)db_size);
	if (at_image_add_segment(img, L.limits_addr, limits, AT_CSDB_LIMITS_SIZE) != 0)
		return -1;

	/* Index banks (0xff fill) */
	rem = index_size;
	for (i = 0; rem > 0; i++) {
		size_t chunk = rem < AT_CSDB_INDEX_BANK ? rem : AT_CSDB_INDEX_BANK;
		uint32_t addr = AT_CSDB_INDEX_BASE + (uint32_t)i * AT_CSDB_BETWEEN_BANKS;
		uint32_t asz = align16((uint32_t)chunk);
		uint8_t *buf = calloc(1, asz);
		if (!buf)
			return -1;
		memset(buf, 0xff, asz);
		if (at_image_add_segment(img, addr, buf, asz) != 0) {
			free(buf);
			return -1;
		}
		free(buf);
		rem -= chunk;
	}

	/* Entry banks (0x00 fill) */
	rem = db_size;
	for (i = 0; rem > 0; i++) {
		size_t chunk = rem < AT_CSDB_ENTRY_BANK ? rem : AT_CSDB_ENTRY_BANK;
		uint32_t addr = L.entries_addr + (uint32_t)i * AT_CSDB_BETWEEN_BANKS;
		uint32_t asz = align16((uint32_t)chunk);
		uint8_t *buf = calloc(1, asz);
		if (!buf)
			return -1;
		if (at_image_add_segment(img, addr, buf, asz) != 0) {
			free(buf);
			return -1;
		}
		free(buf);
		rem -= chunk;
	}

	/* Fill index (virtual contiguous offset into entry stream) */
	entry_offset = 0;
	index_offset = 0;
	index_bank = 0;
	for (i = 0; i < n; i++) {
		uint8_t *p;
		uint32_t addr;

		if (index_offset >= AT_CSDB_INDEX_BANK) {
			index_offset = 0;
			index_bank++;
		}
		addr = AT_CSDB_INDEX_BASE + index_bank * AT_CSDB_BETWEEN_BANKS +
		       index_offset;
		p = seg_ptr(img, addr, AT_CSDB_INDEX_ENTRY);
		if (!p)
			return -1;
		map_set_id(p, users[i].id, 0);
		map_set_index(p, entry_offset);
		entry_offset += (uint32_t)entry_size(&users[i]);
		index_offset += AT_CSDB_INDEX_ENTRY;
	}

	/* Fill entries (may split across banks) */
	entry_bank = 0;
	entry_offset = 0;
	for (i = 0; i < n; i++) {
		uint32_t esz = (uint32_t)encode_entry(entry_buf, &users[i]);

		if (entry_offset + esz > AT_CSDB_ENTRY_BANK) {
			uint32_t n1 = AT_CSDB_ENTRY_BANK - entry_offset;
			uint32_t n2 = esz - n1;
			uint8_t *p;

			if (n1) {
				p = seg_ptr(img,
					    L.entries_addr +
						    entry_bank * AT_CSDB_BETWEEN_BANKS +
						    entry_offset,
					    n1);
				if (!p)
					return -1;
				memcpy(p, entry_buf, n1);
			}
			entry_bank++;
			entry_offset = 0;
			p = seg_ptr(img,
				    L.entries_addr + entry_bank * AT_CSDB_BETWEEN_BANKS +
					    entry_offset,
				    n2);
			if (!p)
				return -1;
			memcpy(p, entry_buf + n1, n2);
			entry_offset = n2;
		} else {
			uint8_t *p = seg_ptr(img,
					     L.entries_addr +
						     entry_bank * AT_CSDB_BETWEEN_BANKS +
						     entry_offset,
					     esz);
			if (!p)
				return -1;
			memcpy(p, entry_buf, esz);
			entry_offset += esz;
		}
	}

	if (model && model[0]) {
		memset(img->model, 0, sizeof(img->model));
		snprintf(img->model, sizeof(img->model), "%s", model);
	}
	return 0;
}
