#include "codeplug.h"
#include "util.h"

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
