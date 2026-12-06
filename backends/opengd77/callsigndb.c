#include "callsigndb.h"

#include "protocol.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* qdmr OpenGD77BaseCallsignDB / OpenGD77CallsignDB / OpenUV380CallsignDB. */
#define OGD_CSDB_HDR 12u
#define OGD_CSDB_BLOCK 32u
#define OGD_CSDB_FMT_COMPRESSED 78u

#define GD77_HDR_ADDR 0x030000u
#define GD77_ENTRIES1 0x0b8000u
#define GD77_SIZE0 0x40000u
#define GD77_SIZE1 0x48000u
#define GD77_ENTRY 0x0fu
#define GD77_TEXT_CHARS 16u

#define UV380_HDR_ADDR 0x050000u
#define UV380_ENTRIES1 0x0d8000u
#define UV380_SIZE0 0x040000u
#define UV380_SIZE1 0xd28000u
#define UV380_ENTRY 0x1bu
#define UV380_TEXT_CHARS 32u

static const char ogd_lut[] =
	" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.";

static size_t align_up(size_t n, size_t block)
{
	return (n + block - 1u) / block * block;
}

static void put_u24_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
}

static int lut_index(char c)
{
	const char *p = strchr(ogd_lut, c);
	if (!p)
		return -1;
	return (int)(p - ogd_lut);
}

/* Pack text to 6-bit LUT codes, 4 chars → 3 bytes (qdmr OpenGD77Base). */
static void pack_text(uint8_t *dst, size_t dst_cap, const char *text,
		      unsigned text_chars)
{
	unsigned codes[40];
	unsigned nc = 0, i, o;
	size_t max_bytes = 3u * text_chars / 4u;

	if (max_bytes > dst_cap)
		max_bytes = dst_cap;
	memset(dst, 0, max_bytes);

	if (text) {
		for (i = 0; text[i] && nc < text_chars; i++) {
			int idx = lut_index(text[i]);
			if (idx < 0)
				continue;
			codes[nc++] = (unsigned)idx;
		}
	}
	while (nc % 4u && nc < (unsigned)(sizeof(codes) / sizeof(codes[0])))
		codes[nc++] = 0;

	for (i = 0, o = 0; i + 3 < nc && o + 2 < max_bytes; i += 4, o += 3) {
		uint32_t enc = ((codes[i] & 0x3fu) << 18) |
			       ((codes[i + 1] & 0x3fu) << 12) |
			       ((codes[i + 2] & 0x3fu) << 6) |
			       (codes[i + 3] & 0x3fu);
		dst[o] = (uint8_t)((enc >> 16) & 0xff);
		dst[o + 1] = (uint8_t)((enc >> 8) & 0xff);
		dst[o + 2] = (uint8_t)(enc & 0xff);
	}
}

static void build_text(char *out, size_t out_sz, const struct cps_user *u)
{
	size_t n = 0;

	out[0] = '\0';
	if (!u || out_sz == 0)
		return;
#define APPEND(s)                                                              \
	do {                                                                   \
		size_t L = strlen(s);                                          \
		if (n && n + 1 < out_sz)                                       \
			out[n++] = ' ';                                        \
		if (n + L >= out_sz)                                           \
			L = out_sz - 1 - n;                                    \
		memcpy(out + n, s, L);                                         \
		n += L;                                                        \
		out[n] = '\0';                                                 \
	} while (0)

	if (u->call[0])
		APPEND(u->call);
	if (u->name[0])
		APPEND(u->name);
	if (u->city[0])
		APPEND(u->city);
	if (u->state[0])
		APPEND(u->state);
	if (u->country[0])
		APPEND(u->country);
#undef APPEND
}

static void encode_entry(uint8_t *raw, size_t entry_size, unsigned text_chars,
			 const struct cps_user *u)
{
	char text[160];

	memset(raw, 0, entry_size);
	put_u24_le(raw, u->id);
	build_text(text, sizeof(text), u);
	pack_text(raw + 3, entry_size > 3 ? entry_size - 3 : 0, text,
		  text_chars);
}

static void write_header(uint8_t *hdr, size_t entry_bin_size, uint32_t count)
{
	memset(hdr, 0, OGD_CSDB_HDR);
	hdr[0] = 'I';
	hdr[1] = 'd';
	hdr[2] = (uint8_t)OGD_CSDB_FMT_COMPRESSED;
	/* qdmr stores 0x4a + binary entry size. */
	hdr[3] = (uint8_t)(0x4a + entry_bin_size);
	hdr[4] = '0';
	hdr[5] = '0';
	hdr[6] = '1';
	ogd_put_u32_le(hdr + 8, count);
}

size_t ogd_callsigndb_max_entries(enum ogd_layout layout)
{
	if (layout == OGD_LAYOUT_UV380) {
		size_t n0 = (UV380_SIZE0 - OGD_CSDB_HDR) / UV380_ENTRY;
		size_t n1 = UV380_SIZE1 / UV380_ENTRY;
		return n0 + n1;
	} else {
		size_t n0 = (GD77_SIZE0 - OGD_CSDB_HDR) / GD77_ENTRY;
		size_t n1 = GD77_SIZE1 / GD77_ENTRY;
		return n0 + n1;
	}
}

int ogd_callsigndb_encode(enum ogd_layout layout, const struct cps_user *users,
			  size_t nusers, struct ogd_csdb *out)
{
	size_t entry_size, text_chars, size0_cap, size1_cap, n0_max, n1_max;
	size_t n, n0, n1, i;
	uint32_t hdr_addr, e1_addr;
	uint8_t *seg0 = NULL, *seg1 = NULL;
	size_t seg0_sz, seg1_sz;

	if (!out || (!users && nusers))
		return -1;
	memset(out, 0, sizeof(*out));

	if (layout == OGD_LAYOUT_UV380) {
		entry_size = UV380_ENTRY;
		text_chars = UV380_TEXT_CHARS;
		size0_cap = UV380_SIZE0;
		size1_cap = UV380_SIZE1;
		hdr_addr = UV380_HDR_ADDR;
		e1_addr = UV380_ENTRIES1;
	} else {
		entry_size = GD77_ENTRY;
		text_chars = GD77_TEXT_CHARS;
		size0_cap = GD77_SIZE0;
		size1_cap = GD77_SIZE1;
		hdr_addr = GD77_HDR_ADDR;
		e1_addr = GD77_ENTRIES1;
	}

	n0_max = (size0_cap - OGD_CSDB_HDR) / entry_size;
	n1_max = size1_cap / entry_size;
	n = nusers;
	if (n > n0_max + n1_max)
		n = n0_max + n1_max;
	if (n == 0)
		return -1;

	n0 = n < n0_max ? n : n0_max;
	n1 = n - n0;

	seg0_sz = align_up(OGD_CSDB_HDR + n0 * entry_size, OGD_CSDB_BLOCK);
	seg0 = calloc(1, seg0_sz);
	if (!seg0)
		return -1;
	write_header(seg0, entry_size, (uint32_t)n);
	for (i = 0; i < n0; i++)
		encode_entry(seg0 + OGD_CSDB_HDR + i * entry_size, entry_size,
			     (unsigned)text_chars, &users[i]);

	if (n1) {
		seg1_sz = align_up(n1 * entry_size, OGD_CSDB_BLOCK);
		seg1 = calloc(1, seg1_sz);
		if (!seg1) {
			free(seg0);
			return -1;
		}
		for (i = 0; i < n1; i++)
			encode_entry(seg1 + i * entry_size, entry_size,
				     (unsigned)text_chars, &users[n0 + i]);
		out->seg1 = seg1;
		out->seg1_size = seg1_sz;
		out->seg1_addr = e1_addr;
	}

	out->seg0 = seg0;
	out->seg0_size = seg0_sz;
	out->seg0_addr = hdr_addr;
	return 0;
}

void ogd_callsigndb_free(struct ogd_csdb *db)
{
	if (!db)
		return;
	free(db->seg0);
	free(db->seg1);
	memset(db, 0, sizeof(*db));
}

int ogd_callsigndb_write(struct ogd_dev *dev, const struct ogd_csdb *csdb,
			 cps_progress_fn cb, void *ud)
{
	uint64_t total, done = 0;
	uint32_t off;

	if (!dev || !csdb || !csdb->seg0)
		return -1;

	total = csdb->seg0_size + csdb->seg1_size;
	if (ogd_cps_begin_write(dev) != 0)
		return -1;

	for (off = 0; off < csdb->seg0_size; off += OGD_BLOCK) {
		if (ogd_write_blocks(dev, OGD_FLASH, csdb->seg0_addr + off,
				     csdb->seg0 + off, OGD_BLOCK) != 0) {
			(void)ogd_cps_end(dev);
			return -1;
		}
		done += OGD_BLOCK;
		if (cb)
			cb((unsigned long)done, (unsigned long)total, "write",
			   ud);
	}
	if (csdb->seg1 && csdb->seg1_size) {
		for (off = 0; off < csdb->seg1_size; off += OGD_BLOCK) {
			if (ogd_write_blocks(dev, OGD_FLASH,
					     csdb->seg1_addr + off,
					     csdb->seg1 + off, OGD_BLOCK) != 0) {
				(void)ogd_cps_end(dev);
				return -1;
			}
			done += OGD_BLOCK;
			if (cb)
				cb((unsigned long)done, (unsigned long)total,
				   "write", ud);
		}
	}

	if (ogd_flash_finish(dev) != 0) {
		(void)ogd_cps_end(dev);
		return -1;
	}
	return ogd_cps_end(dev);
}
