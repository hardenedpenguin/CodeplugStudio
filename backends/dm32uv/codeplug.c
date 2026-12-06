#include "codeplug.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

#define CH_OFF_NAME    0x00
#define CH_OFF_RX      0x10
#define CH_OFF_TX      0x14
#define CH_OFF_FLAGS0  0x18
#define CH_OFF_FLAGS1  0x19
#define CH_OFF_FLAGS2  0x1a
#define CH_OFF_FLAGS3  0x1d
#define CH_OFF_RX_TONE 0x21
#define CH_OFF_TX_TONE 0x23

static unsigned channel_bank(unsigned index)
{
	if (index < DM_CH_IN_BLOCK0)
		return 0;
	index -= DM_CH_IN_BLOCK0;
	return 1 + index / DM_CH_PER_BLOCK;
}

static unsigned index_in_bank(unsigned index)
{
	if (index < DM_CH_IN_BLOCK0)
		return index;
	index -= DM_CH_IN_BLOCK0;
	return index % DM_CH_PER_BLOCK;
}

static uint32_t channel_addr(unsigned index)
{
	unsigned block = channel_bank(index);
	unsigned idx = index_in_bank(index);
	uint32_t base = DM_CH_BANK0;

	if (block == 0)
		return base + 0x10u + idx * DM_CH_SIZE;
	return base + block * DM_BLOCK + idx * DM_CH_SIZE;
}

static uint32_t channel_ext_addr(unsigned index)
{
	unsigned block = index / DM_CH_EXT_PER_BLOCK;
	unsigned idx = index % DM_CH_EXT_PER_BLOCK;
	return DM_CH_EXT_BANK0 + block * DM_BLOCK + idx * 2u;
}

static int channel_count(const struct dm_image *img)
{
	const uint8_t *p = dm_image_ptr(img, DM_CH_BANK0, 2);
	if (!p)
		return 0;
	return (int)dm_u16_le(p);
}

static void set_channel_count(struct dm_image *img, int n)
{
	uint8_t *p;
	if (dm_image_ensure_block(img, DM_CH_BANK0) != 0)
		return;
	p = dm_image_ptr_mut(img, DM_CH_BANK0, 2);
	if (p)
		dm_put_u16_le(p, (uint16_t)n);
}

static void ch_from_raw(const uint8_t *raw, const uint8_t *ext, int number,
			struct cps_channel *out)
{
	unsigned type, contact;

	memset(out, 0, sizeof(*out));
	out->number = number;
	dm_read_ascii(raw + CH_OFF_NAME, 16, out->name, sizeof(out->name));
	out->rx_hz = dm_bcd8_le_get(raw + CH_OFF_RX) * 10u;
	if (dm_u32_le(raw + CH_OFF_TX) != 0xffffffffu)
		out->tx_hz = dm_bcd8_le_get(raw + CH_OFF_TX) * 10u;
	type = dm_uN_get(raw, CH_OFF_FLAGS0, 4, 2);
	out->modulation = (type == 1 || type == 3) ? 1 : 0;
	out->rx_only = (uint8_t)dm_bit_get(raw, CH_OFF_FLAGS0, 3);
	out->tx_power = dm_uN_get(raw, CH_OFF_FLAGS0, 1, 2) ? 1 : 0;
	out->bandwidth = dm_bit_get(raw, CH_OFF_FLAGS1, 7) ? 0 : 1; /* wide bit */
	out->scan_list = (int)dm_uN_get(raw, CH_OFF_FLAGS1, 2, 5);
	out->timeslot = dm_bit_get(raw, CH_OFF_FLAGS3, 4) ? 2 : 1;
	out->color_code = (uint8_t)dm_uN_get(raw, CH_OFF_FLAGS3, 0, 4);
	out->rx_group = (int)dm_uN_get(raw, 0x1f, 0, 6);
	out->rx_tone = dm_decode_tone(dm_u16_le(raw + CH_OFF_RX_TONE));
	out->tx_tone = dm_decode_tone(dm_u16_le(raw + CH_OFF_TX_TONE));
	if (ext) {
		contact = (dm_uN_get(ext, 0, 4, 4) << 8) | ext[1];
		out->contact = contact > 0 ? (int)contact : 0;
	}
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, uint8_t *ext, const struct cps_channel *in)
{
	dm_write_ascii(raw + CH_OFF_NAME, 16, in->name);
	dm_bcd8_le_set(raw + CH_OFF_RX, in->rx_hz / 10u);
	if (in->tx_hz)
		dm_bcd8_le_set(raw + CH_OFF_TX, in->tx_hz / 10u);
	else
		dm_put_u32_le(raw + CH_OFF_TX, 0xffffffffu);
	dm_uN_set(raw, CH_OFF_FLAGS0, 4, 2, in->modulation ? 1 : 0);
	dm_bit_set(raw, CH_OFF_FLAGS0, 3, in->rx_only != 0);
	dm_uN_set(raw, CH_OFF_FLAGS0, 1, 2, in->tx_power ? 2 : 0); /* high/low */
	dm_bit_set(raw, CH_OFF_FLAGS1, 7, in->bandwidth == 0);
	dm_uN_set(raw, CH_OFF_FLAGS1, 2, 5, (unsigned)(in->scan_list & 0x1f));
	dm_bit_set(raw, CH_OFF_FLAGS3, 4, in->timeslot == 2);
	dm_uN_set(raw, CH_OFF_FLAGS3, 0, 4, in->color_code & 0x0f);
	dm_uN_set(raw, 0x1f, 0, 6, (unsigned)(in->rx_group & 0x3f));
	dm_put_u16_le(raw + CH_OFF_RX_TONE, dm_encode_tone(in->rx_tone));
	dm_put_u16_le(raw + CH_OFF_TX_TONE, dm_encode_tone(in->tx_tone));
	if (ext) {
		unsigned ci = in->contact > 0 ? (unsigned)in->contact : 0;
		dm_put_u16_le(ext, 0x0001);
		dm_uN_set(ext, 0, 4, 4, (ci >> 8) & 0xf);
		ext[1] = (uint8_t)(ci & 0xff);
	}
}

static int ch_fields_equal(const struct cps_channel *a, const struct cps_channel *b)
{
	return a->number == b->number && strcmp(a->name, b->name) == 0 &&
	       a->rx_hz == b->rx_hz && a->tx_hz == b->tx_hz &&
	       a->rx_tone == b->rx_tone && a->tx_tone == b->tx_tone &&
	       a->modulation == b->modulation && a->bandwidth == b->bandwidth &&
	       a->tx_power == b->tx_power && a->rx_only == b->rx_only &&
	       a->color_code == b->color_code && a->timeslot == b->timeslot &&
	       a->contact == b->contact && a->scan_list == b->scan_list &&
	       a->rx_group == b->rx_group;
}

int dm_cp_list_channels(const struct dm_image *img, struct cps_channel *out,
			size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = channel_count(img);
	if (count < 0)
		return -1;
	if (count > (int)DM_CH_MAX)
		count = (int)DM_CH_MAX;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw = dm_image_ptr(img, channel_addr((unsigned)i),
						  DM_CH_SIZE);
		const uint8_t *ext =
			dm_image_ptr(img, channel_ext_addr((unsigned)i), 2);
		if (!raw)
			continue;
		ch_from_raw(raw, ext, i + 1, &out[n++]);
	}
	return n;
}

int dm_cp_get_channel(const struct dm_image *img, int number,
		      struct cps_channel *out)
{
	const uint8_t *raw, *ext;
	int count;

	if (!img || !out || number < 1 || number > (int)DM_CH_MAX)
		return -1;
	count = channel_count(img);
	if (number > count)
		return -1;
	raw = dm_image_ptr(img, channel_addr((unsigned)(number - 1)), DM_CH_SIZE);
	ext = dm_image_ptr(img, channel_ext_addr((unsigned)(number - 1)), 2);
	if (!raw)
		return -1;
	ch_from_raw(raw, ext, number, out);
	return 0;
}

int dm_cp_put_channel(struct dm_image *img, const struct cps_channel *in)
{
	unsigned idx;
	uint32_t addr, eaddr;
	uint8_t *raw, *ext;
	struct cps_channel existing;
	uint16_t save_rx = 0, save_tx = 0;
	int count, had;

	if (!img || !in || in->number < 1 || in->number > (int)DM_CH_MAX)
		return -1;
	idx = (unsigned)(in->number - 1);
	addr = channel_addr(idx);
	eaddr = channel_ext_addr(idx);
	if (dm_image_ensure_block(img, addr) != 0)
		return -1;
	if (dm_image_ensure_block(img, eaddr) != 0)
		return -1;
	raw = dm_image_ptr_mut(img, addr, DM_CH_SIZE);
	ext = dm_image_ptr_mut(img, eaddr, 2);
	if (!raw || !ext)
		return -1;

	count = channel_count(img);
	had = in->number <= count;

	if (in->empty) {
		/* Shrinking by clearing last entries only — keep count if mid-gap. */
		if (had && in->number == count)
			set_channel_count(img, count - 1);
		memset(raw, 0, DM_CH_SIZE);
		dm_put_u16_le(ext, 0x0001);
		return 0;
	}

	if (had) {
		ch_from_raw(raw, ext, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
		save_rx = dm_u16_le(raw + CH_OFF_RX_TONE);
		save_tx = dm_u16_le(raw + CH_OFF_TX_TONE);
	} else {
		memset(raw, 0, DM_CH_SIZE);
		dm_put_u16_le(ext, 0x0001);
		memset(&existing, 0, sizeof(existing));
	}

	ch_to_raw(raw, ext, in);
	if (had) {
		if (existing.rx_tone == in->rx_tone)
			dm_put_u16_le(raw + CH_OFF_RX_TONE, save_rx);
		if (existing.tx_tone == in->tx_tone)
			dm_put_u16_le(raw + CH_OFF_TX_TONE, save_tx);
	}
	if (in->number > count)
		set_channel_count(img, in->number);
	return 0;
}

/* ---------- contacts / zones / scan / RX groups (qdmr DM32UV layouts) ---------- */

static uint32_t contact_addr(unsigned index)
{
	unsigned block = index / DM_CONTACTS_PER_BLOCK;
	unsigned idx = index % DM_CONTACTS_PER_BLOCK;

	return DM_CONTACT_BANKS + block * DM_BLOCK_SIZE + idx * DM_CONTACT_SIZE;
}

static uint32_t zone_addr(unsigned index)
{
	unsigned block = index / DM_ZONES_PER_BLOCK;
	unsigned idx = index % DM_ZONES_PER_BLOCK;
	uint32_t base = DM_ZONE_BANKS;

	if (block == 0)
		return base + DM_ZONE_DATA_OFF + idx * DM_ZONE_SIZE;
	return base + block * DM_BLOCK_SIZE + idx * DM_ZONE_SIZE;
}

static uint32_t scan_addr(unsigned index)
{
	return DM_SCAN_LIST_BANK + DM_SCAN_DATA_OFF + index * DM_SCAN_SIZE;
}

static uint32_t rxg_addr(unsigned index)
{
	return DM_GROUP_LIST_BANK + DM_RXG_DATA_OFF + index * DM_RXG_SIZE;
}

static int contact_count(const struct dm_image *img)
{
	const uint8_t *p = dm_image_ptr(img, DM_CONTACT_INDEX, 2);

	return p ? (int)dm_u16_le(p) : 0;
}

static int zone_count(const struct dm_image *img)
{
	const uint8_t *p = dm_image_ptr(img, DM_ZONE_BANKS, 1);

	return p ? (int)p[0] : 0;
}

static int scan_count(const struct dm_image *img)
{
	const uint8_t *p = dm_image_ptr(img, DM_SCAN_LIST_BANK, 1);

	return p ? (int)p[0] : 0;
}

/* Contact index: inverted bitmap (0 bit = present). */
static int contact_bitmap_encoded(const uint8_t *bmp, unsigned idx)
{
	return (bmp[idx / 8] & (1u << (idx % 8))) == 0;
}

static void contact_bitmap_enable_first(uint8_t *bmp, size_t bmp_sz, unsigned n)
{
	unsigned byte = n / 8;
	unsigned bit = n % 8;

	memset(bmp, 0xff, bmp_sz);
	if (byte)
		memset(bmp, 0x00, byte);
	for (unsigned i = 0; i < bit; i++)
		bmp[byte] &= (uint8_t)~(1u << i);
}

static void group_bitmap_enable_first(uint8_t *bmp, size_t bmp_sz, unsigned n)
{
	unsigned byte = n / 8;
	unsigned bit = n % 8;

	memset(bmp, 0x00, bmp_sz);
	if (byte)
		memset(bmp, 0xff, byte);
	for (unsigned i = 0; i < bit; i++)
		bmp[byte] |= (uint8_t)(1u << i);
}

static int group_bitmap_encoded(const uint8_t *bmp, unsigned idx)
{
	return (bmp[idx / 8] & (1u << (idx % 8))) != 0;
}

static int cps_type_from_dm(uint8_t t)
{
	if (t == 4)
		return 1; /* group */
	if (t == 5)
		return 2; /* all */
	return 0; /* private (3) */
}

static uint8_t dm_type_from_cps(int type)
{
	if (type == 1)
		return 4;
	if (type == 2)
		return 5;
	return 3;
}

static void contact_from_raw(const uint8_t *raw, int number, struct cps_contact *out)
{
	memset(out, 0, sizeof(*out));
	out->number = number;
	dm_read_ascii(raw + 0x02, 16, out->name, sizeof(out->name));
	out->id = dm_u24_le(raw + 0x13);
	out->type = cps_type_from_dm(raw[0x16]);
}

static int contact_get_raw(const struct dm_image *img, unsigned index,
			   const uint8_t **raw_out)
{
	const uint8_t *idx_blk;
	const uint8_t *raw;

	idx_blk = dm_image_ptr(img, DM_CONTACT_INDEX, DM_BLOCK_SIZE);
	if (!idx_blk)
		return -1;
	if (!contact_bitmap_encoded(idx_blk + 0x10, index))
		return -1;
	raw = dm_image_ptr(img, contact_addr(index), DM_CONTACT_SIZE);
	if (!raw)
		return -1;
	if (raw_out)
		*raw_out = raw;
	return 0;
}

static int rebuild_contact_index(struct dm_image *img, int count)
{
	uint8_t *blk;
	unsigned priv = 0, group = 0;
	unsigned order[DM_NUM_CONTACTS];
	unsigned norder = 0;

	if (count < 0 || count > (int)DM_NUM_CONTACTS)
		return -1;
	if (dm_image_ensure_block(img, DM_CONTACT_INDEX) != 0)
		return -1;
	blk = dm_image_ptr_mut(img, DM_CONTACT_INDEX, DM_BLOCK_SIZE);
	if (!blk)
		return -1;

	dm_put_u16_le(blk + 0x00, (uint16_t)count);
	contact_bitmap_enable_first(blk + 0x10, 0x64, (unsigned)count);

	for (int i = 0; i < count; i++) {
		const uint8_t *raw =
			dm_image_ptr(img, contact_addr((unsigned)i), DM_CONTACT_SIZE);
		uint8_t t = 3;
		uint16_t entry;

		if (raw)
			t = raw[0x16];
		if (t == 3)
			priv++;
		else if (t == 4)
			group++;
		entry = (uint16_t)(((unsigned)t << 12) | ((unsigned)(i + 1) & 0x0fffu));
		dm_put_u16_le(blk + 0x0100 + (unsigned)i * 2u, entry);
		order[norder++] = (unsigned)i;
	}
	dm_put_u16_le(blk + 0x02, (uint16_t)group);
	dm_put_u16_le(blk + 0x04, (uint16_t)priv);

	/* Sorted index by DMR ID (stable for ties). */
	for (unsigned a = 1; a < norder; a++) {
		unsigned key = order[a];
		uint32_t kid = 0;
		const uint8_t *raw =
			dm_image_ptr(img, contact_addr(key), DM_CONTACT_SIZE);
		int j;

		if (raw)
			kid = dm_u24_le(raw + 0x13);
		j = (int)a - 1;
		while (j >= 0) {
			uint32_t jid = 0;
			const uint8_t *jr =
				dm_image_ptr(img, contact_addr(order[j]), DM_CONTACT_SIZE);

			if (jr)
				jid = dm_u24_le(jr + 0x13);
			if (jid <= kid)
				break;
			order[j + 1] = order[j];
			j--;
		}
		order[j + 1] = key;
	}
	for (unsigned i = 0; i < norder; i++) {
		const uint8_t *raw =
			dm_image_ptr(img, contact_addr(order[i]), DM_CONTACT_SIZE);
		uint8_t t = raw ? raw[0x16] : 3;
		uint16_t entry =
			(uint16_t)(((unsigned)t << 12) | ((order[i] + 1u) & 0x0fffu));

		dm_put_u16_le(blk + 0x0740 + i * 2u, entry);
	}
	for (unsigned i = norder; i < DM_NUM_CONTACTS; i++)
		dm_put_u16_le(blk + 0x0740 + i * 2u, 0xffff);
	for (int i = count; i < (int)DM_NUM_CONTACTS; i++)
		dm_put_u16_le(blk + 0x0100 + (unsigned)i * 2u, 0xffff);
	return 0;
}

int dm_cp_list_contacts(const struct dm_image *img, struct cps_contact *out,
			size_t cap)
{
	const uint8_t *idx_blk;
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	idx_blk = dm_image_ptr(img, DM_CONTACT_INDEX, DM_BLOCK_SIZE);
	if (!idx_blk)
		return 0;
	count = (int)dm_u16_le(idx_blk);
	if (count > (int)DM_NUM_CONTACTS)
		count = (int)DM_NUM_CONTACTS;
	for (int i = 0, c = 0; i < (int)DM_NUM_CONTACTS && c < count && (size_t)n < cap;
	     i++) {
		const uint8_t *raw;

		if (!contact_bitmap_encoded(idx_blk + 0x10, (unsigned)i))
			continue;
		raw = dm_image_ptr(img, contact_addr((unsigned)i), DM_CONTACT_SIZE);
		if (!raw)
			continue;
		contact_from_raw(raw, i + 1, &out[n++]);
		c++;
	}
	return n;
}

int dm_cp_put_contact(struct dm_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	uint32_t addr;
	int count, new_count;
	const uint8_t *existing_raw;

	if (!img || !in || in->number < 1 || in->number > (int)DM_NUM_CONTACTS)
		return -1;
	if (!img->have)
		return -1;

	addr = contact_addr((unsigned)(in->number - 1));
	if (dm_image_ensure_block(img, addr) != 0)
		return -1;
	if (dm_image_ensure_block(img, DM_CONTACT_INDEX) != 0)
		return -1;

	count = contact_count(img);
	if (in->number <= count &&
	    contact_get_raw(img, (unsigned)(in->number - 1), &existing_raw) == 0) {
		struct cps_contact existing;

		contact_from_raw(existing_raw, in->number, &existing);
		if (existing.id == in->id && existing.type == in->type &&
		    strcmp(existing.name, in->name) == 0)
			return 0;
	}

	raw = dm_image_ptr_mut(img, addr, DM_CONTACT_SIZE);
	if (!raw)
		return -1;
	memset(raw, 0, DM_CONTACT_SIZE);
	dm_write_ascii(raw + 0x02, 16, in->name);
	dm_put_u24_le(raw + 0x13, in->id);
	raw[0x16] = dm_type_from_cps(in->type);

	new_count = count;
	if (in->number > new_count)
		new_count = in->number;
	return rebuild_contact_index(img, new_count);
}

static void zone_collect(const uint8_t *raw, int number, struct cps_zone *out)
{
	unsigned cnt;

	memset(out, 0, sizeof(*out));
	out->number = number;
	dm_read_ascii(raw, 16, out->name, sizeof(out->name));
	cnt = raw[0x10];
	if (cnt > DM_ZONE_MEMBERS)
		cnt = DM_ZONE_MEMBERS;
	for (unsigned i = 0; i < cnt && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
		uint16_t v = dm_u16_le(raw + 0x11 + i * 2);

		if (!v)
			continue;
		out->channels[out->nchannels++] = (int)v; /* already 1-based */
	}
}

int dm_cp_list_zones(const struct dm_image *img, struct cps_zone *out, size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = zone_count(img);
	if (count > (int)DM_NUM_ZONES)
		count = (int)DM_NUM_ZONES;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw =
			dm_image_ptr(img, zone_addr((unsigned)i), DM_ZONE_SIZE);
		char name[32];

		if (!raw)
			continue;
		dm_read_ascii(raw, 16, name, sizeof(name));
		if (!name[0])
			continue;
		zone_collect(raw, i + 1, &out[n++]);
	}
	return n;
}

int dm_cp_get_zone(const struct dm_image *img, int number, struct cps_zone *out)
{
	const uint8_t *raw;
	int count;
	char name[32];

	if (!img || !out || number < 1 || number > (int)DM_NUM_ZONES)
		return -1;
	count = zone_count(img);
	if (number > count)
		return -1;
	raw = dm_image_ptr(img, zone_addr((unsigned)(number - 1)), DM_ZONE_SIZE);
	if (!raw)
		return -1;
	dm_read_ascii(raw, 16, name, sizeof(name));
	if (!name[0])
		return -1;
	zone_collect(raw, number, out);
	return 0;
}

int dm_cp_put_zone(struct dm_image *img, const struct cps_zone *in)
{
	uint8_t *raw;
	uint8_t *bank;
	uint32_t addr;
	int count, m;

	if (!img || !in || in->number < 1 || in->number > (int)DM_NUM_ZONES)
		return -1;
	if (!img->have)
		return -1;
	addr = zone_addr((unsigned)(in->number - 1));
	if (dm_image_ensure_block(img, DM_ZONE_BANKS) != 0)
		return -1;
	if (dm_image_ensure_block(img, addr) != 0)
		return -1;
	raw = dm_image_ptr_mut(img, addr, DM_ZONE_SIZE);
	if (!raw)
		return -1;
	memset(raw, 0, DM_ZONE_SIZE);
	dm_write_ascii(raw, 16, in->name);
	m = 0;
	for (int i = 0; i < in->nchannels && m < (int)DM_ZONE_MEMBERS; i++) {
		if (in->channels[i] < 1)
			continue;
		dm_put_u16_le(raw + 0x11 + m * 2, (uint16_t)in->channels[i]);
		m++;
	}
	raw[0x10] = (uint8_t)m;
	bank = dm_image_ptr_mut(img, DM_ZONE_BANKS, 1);
	if (!bank)
		return -1;
	count = bank[0];
	if (in->number > count)
		bank[0] = (uint8_t)in->number;
	return 0;
}

int dm_cp_list_scan_lists(const struct dm_image *img, struct cps_scan_list *out,
			  size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = scan_count(img);
	if (count > (int)DM_NUM_SCAN)
		count = (int)DM_NUM_SCAN;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw =
			dm_image_ptr(img, scan_addr((unsigned)i), DM_SCAN_SIZE);
		char name[32];
		unsigned mcount;

		if (!raw)
			continue;
		dm_read_ascii(raw, 11, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		mcount = raw[0x0b];
		if (mcount > DM_SCAN_MEMBERS)
			mcount = DM_SCAN_MEMBERS;
		for (unsigned m = 0; m < mcount && out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t v = dm_u16_le(raw + 0x18 + m * 2);

			if (!v)
				continue; /* 0 = "current channel" */
			out[n].members[out[n].nmembers++] = (int)v;
		}
		n++;
	}
	return n;
}

int dm_cp_put_scan_list(struct dm_image *img, const struct cps_scan_list *in)
{
	uint8_t *raw;
	uint8_t *bank;
	int count, m;
	uint8_t save[0x18 - 0x0c];

	if (!img || !in || in->number < 1 || in->number > (int)DM_NUM_SCAN)
		return -1;
	if (!img->have)
		return -1;
	if (dm_image_ensure_block(img, DM_SCAN_LIST_BANK) != 0)
		return -1;
	raw = dm_image_ptr_mut(img, scan_addr((unsigned)(in->number - 1)),
			       DM_SCAN_SIZE);
	if (!raw)
		return -1;

	count = scan_count(img);
	if (in->number <= count)
		memcpy(save, raw + 0x0c, sizeof(save));
	else
		memset(save, 0, sizeof(save));

	memset(raw, 0, DM_SCAN_SIZE);
	memcpy(raw + 0x0c, save, sizeof(save));
	dm_write_ascii(raw, 11, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < (int)DM_SCAN_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		dm_put_u16_le(raw + 0x18 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	raw[0x0b] = (uint8_t)m;
	bank = dm_image_ptr_mut(img, DM_SCAN_LIST_BANK, 1);
	if (!bank)
		return -1;
	if (in->number > count)
		bank[0] = (uint8_t)in->number;
	return 0;
}

static int contact_number_for_id(const struct dm_image *img, uint32_t id)
{
	const uint8_t *idx_blk;
	int count;

	if (!id)
		return 0;
	idx_blk = dm_image_ptr(img, DM_CONTACT_INDEX, DM_BLOCK_SIZE);
	if (!idx_blk)
		return 0;
	count = (int)dm_u16_le(idx_blk);
	if (count > (int)DM_NUM_CONTACTS)
		count = (int)DM_NUM_CONTACTS;
	for (int i = 0, c = 0; i < (int)DM_NUM_CONTACTS && c < count; i++) {
		const uint8_t *raw;

		if (!contact_bitmap_encoded(idx_blk + 0x10, (unsigned)i))
			continue;
		raw = dm_image_ptr(img, contact_addr((unsigned)i), DM_CONTACT_SIZE);
		c++;
		if (!raw)
			continue;
		if (dm_u24_le(raw + 0x13) == id)
			return i + 1;
	}
	return 0;
}

static uint32_t contact_id_for_number(const struct dm_image *img, int number)
{
	const uint8_t *raw;

	if (number < 1 || number > (int)DM_NUM_CONTACTS)
		return 0;
	if (contact_get_raw(img, (unsigned)(number - 1), &raw) != 0)
		return 0;
	return dm_u24_le(raw + 0x13);
}

int dm_cp_list_rx_groups(const struct dm_image *img, struct cps_rx_group *out,
			 size_t cap)
{
	const uint8_t *bank;
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	bank = dm_image_ptr(img, DM_GROUP_LIST_BANK, DM_BLOCK_SIZE);
	if (!bank)
		return 0;
	for (int i = 0; i < (int)DM_NUM_RX_GROUPS && (size_t)n < cap; i++) {
		const uint8_t *raw;
		char name[32];

		if (!group_bitmap_encoded(bank, (unsigned)i))
			continue;
		raw = dm_image_ptr(img, rxg_addr((unsigned)i), DM_RXG_SIZE);
		if (!raw)
			continue;
		dm_read_ascii(raw, 11, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		for (unsigned m = 0; m < DM_RXG_MEMBERS && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint32_t id = dm_u24_le(raw + 0x0b + m * 3);
			int cn;

			if (!id)
				continue;
			cn = contact_number_for_id(img, id);
			if (cn > 0)
				out[n].members[out[n].nmembers++] = cn;
		}
		n++;
	}
	return n;
}

int dm_cp_put_rx_group(struct dm_image *img, const struct cps_rx_group *in)
{
	uint8_t *bank;
	uint8_t *raw;
	int m;
	unsigned max_on = 0;

	if (!img || !in || in->number < 1 || in->number > (int)DM_NUM_RX_GROUPS)
		return -1;
	if (!img->have)
		return -1;
	if (dm_image_ensure_block(img, DM_GROUP_LIST_BANK) != 0)
		return -1;
	bank = dm_image_ptr_mut(img, DM_GROUP_LIST_BANK, DM_BLOCK_SIZE);
	raw = dm_image_ptr_mut(img, rxg_addr((unsigned)(in->number - 1)), DM_RXG_SIZE);
	if (!bank || !raw)
		return -1;

	memset(raw, 0, DM_RXG_SIZE);
	dm_write_ascii(raw, 11, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < (int)DM_RXG_MEMBERS; i++) {
		uint32_t id = contact_id_for_number(img, in->members[i]);

		if (!id)
			continue;
		dm_put_u24_le(raw + 0x0b + m * 3, id);
		m++;
	}

	/* Keep bitmap contiguous for slots 1..max used (qdmr enableFirst style). */
	for (unsigned i = 0; i < DM_NUM_RX_GROUPS; i++) {
		if (group_bitmap_encoded(bank, i) || i + 1 == (unsigned)in->number)
			max_on = i + 1;
	}
	if ((unsigned)in->number > max_on)
		max_on = (unsigned)in->number;
	group_bitmap_enable_first(bank, 4, max_on);
	return 0;
}
