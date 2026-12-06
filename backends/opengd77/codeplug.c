#include "codeplug.h"
#include "util.h"

#include <string.h>

#define CH_OFF_NAME     0x00
#define CH_OFF_RX       0x10
#define CH_OFF_TX       0x14
#define CH_OFF_MODE     0x18
#define CH_OFF_SCAN     0x1f
#define CH_OFF_RX_TONE  0x20
#define CH_OFF_TX_TONE  0x22
#define CH_OFF_TX_CC    0x2a
#define CH_OFF_RX_GROUP 0x2b
#define CH_OFF_RX_CC    0x2c
#define CH_OFF_CONTACT  0x2e

static int channel_enabled(const uint8_t *bank, unsigned idx)
{
	return ogd_bit_get(bank, idx / 8, idx % 8);
}

static void channel_enable(uint8_t *bank, unsigned idx, int on)
{
	ogd_bit_set(bank, idx / 8, idx % 8, on);
}

static uint8_t *channel_raw(uint8_t *bank, unsigned idx)
{
	return bank + 0x10 + idx * OGD_CHANNEL_SIZE;
}

static const uint8_t *channel_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + 0x10 + idx * OGD_CHANNEL_SIZE;
}

static void ch_from_raw(const uint8_t *raw, int number, struct cps_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->number = number;
	ogd_read_ascii(raw + CH_OFF_NAME, 16, out->name, sizeof(out->name));
	out->rx_hz = ogd_bcd8_le_get(raw + CH_OFF_RX) * 10u;
	out->tx_hz = ogd_bcd8_le_get(raw + CH_OFF_TX) * 10u;
	out->modulation = (raw[CH_OFF_MODE] == 1) ? 1 : 0;
	out->rx_tone = ogd_decode_tone(ogd_u16_le(raw + CH_OFF_RX_TONE));
	out->tx_tone = ogd_decode_tone(ogd_u16_le(raw + CH_OFF_TX_TONE));
	out->scan_list = raw[CH_OFF_SCAN];
	out->color_code = raw[CH_OFF_TX_CC] & 0x0f;
	out->rx_group = raw[CH_OFF_RX_GROUP];
	{
		uint16_t ci = ogd_u16_le(raw + CH_OFF_CONTACT);
		out->contact = ci > 0 ? (int)ci : 0;
	}
	out->timeslot = ogd_bit_get(raw, 0x31, 6) ? 2 : 1;
	out->rx_only = (uint8_t)ogd_bit_get(raw, 0x33, 2);
	out->bandwidth = ogd_bit_get(raw, 0x33, 1) ? 0 : 1;
	out->tx_power = (uint8_t)ogd_bit_get(raw, 0x33, 7);
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, const struct cps_channel *in)
{
	ogd_write_ascii(raw + CH_OFF_NAME, 16, in->name);
	ogd_bcd8_le_set(raw + CH_OFF_RX, in->rx_hz / 10u);
	ogd_bcd8_le_set(raw + CH_OFF_TX, in->tx_hz / 10u);
	raw[CH_OFF_MODE] = in->modulation ? 1 : 0;
	raw[CH_OFF_SCAN] = (uint8_t)(in->scan_list & 0xff);
	ogd_put_u16_le(raw + CH_OFF_RX_TONE, ogd_encode_tone(in->rx_tone));
	ogd_put_u16_le(raw + CH_OFF_TX_TONE, ogd_encode_tone(in->tx_tone));
	raw[CH_OFF_TX_CC] = in->color_code & 0x0f;
	raw[CH_OFF_RX_CC] = in->color_code & 0x0f;
	raw[CH_OFF_RX_GROUP] = (uint8_t)(in->rx_group & 0xff);
	ogd_put_u16_le(raw + CH_OFF_CONTACT,
		       in->contact > 0 ? (uint16_t)in->contact : 0);
	ogd_bit_set(raw, 0x31, 6, in->timeslot == 2);
	ogd_bit_set(raw, 0x33, 2, in->rx_only != 0);
	ogd_bit_set(raw, 0x33, 1, in->bandwidth == 0);
	ogd_bit_set(raw, 0x33, 7, in->tx_power != 0);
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

static int split_number(int number, unsigned *bank, unsigned *idx)
{
	if (number < 1 || number > OGD_NUM_CHANNELS)
		return -1;
	*bank = (unsigned)(number - 1) / 128u;
	*idx = (unsigned)(number - 1) % 128u;
	return 0;
}

int ogd_cp_list_channels(const struct ogd_image *img, struct cps_channel *out,
			 size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	for (unsigned b = 0; b < OGD_NUM_CHANNEL_BANKS && (size_t)n < cap; b++) {
		enum ogd_mem mem;
		uint32_t addr;
		const uint8_t *bank;

		ogd_channel_bank_loc(img->layout, b, &mem, &addr);
		bank = ogd_image_ptr(img, mem, addr, OGD_CHANNEL_BANK_SIZE);
		if (!bank)
			continue;
		for (unsigned i = 0; i < 128 && (size_t)n < cap; i++) {
			if (!channel_enabled(bank, i))
				continue;
			ch_from_raw(channel_raw_c(bank, i),
				    (int)(b * 128u + i + 1), &out[n++]);
		}
	}
	return n;
}

int ogd_cp_get_channel(const struct ogd_image *img, int number,
		       struct cps_channel *out)
{
	unsigned bank, idx;
	enum ogd_mem mem;
	uint32_t addr;
	const uint8_t *bp;

	if (!img || !out || split_number(number, &bank, &idx) != 0)
		return -1;
	ogd_channel_bank_loc(img->layout, bank, &mem, &addr);
	bp = ogd_image_ptr(img, mem, addr, OGD_CHANNEL_BANK_SIZE);
	if (!bp || !channel_enabled(bp, idx))
		return -1;
	ch_from_raw(channel_raw_c(bp, idx), number, out);
	return 0;
}

int ogd_cp_put_channel(struct ogd_image *img, const struct cps_channel *in)
{
	unsigned bank, idx;
	enum ogd_mem mem;
	uint32_t addr;
	uint8_t *bp;
	uint8_t *raw;
	struct cps_channel existing;
	uint16_t save_rx_tone = 0, save_tx_tone = 0;
	int had;

	if (!img || !in || split_number(in->number, &bank, &idx) != 0)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	ogd_channel_bank_loc(img->layout, bank, &mem, &addr);
	bp = ogd_image_ptr_mut(img, mem, addr, OGD_CHANNEL_BANK_SIZE);
	if (!bp)
		return -1;
	raw = channel_raw(bp, idx);
	had = channel_enabled(bp, idx);

	if (in->empty) {
		if (had)
			channel_enable(bp, idx, 0);
		return 0;
	}

	if (had) {
		ch_from_raw(raw, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
		save_rx_tone = ogd_u16_le(raw + CH_OFF_RX_TONE);
		save_tx_tone = ogd_u16_le(raw + CH_OFF_TX_TONE);
	} else {
		memset(raw, 0xff, OGD_CHANNEL_SIZE);
		ogd_write_ascii(raw + CH_OFF_NAME, 16, "");
		ogd_bcd8_le_set(raw + CH_OFF_RX, 0);
		ogd_bcd8_le_set(raw + CH_OFF_TX, 0);
		raw[CH_OFF_MODE] = 0;
		raw[0x19] = 0;
		raw[0x1a] = 0;
		raw[0x1b] = 0;
		raw[0x1c] = 0;
		raw[0x1d] = 0;
		raw[0x1e] = 0x50;
		raw[CH_OFF_SCAN] = 0;
		ogd_put_u16_le(raw + CH_OFF_RX_TONE, 0xffff);
		ogd_put_u16_le(raw + CH_OFF_TX_TONE, 0xffff);
		raw[0x24] = 0;
		raw[0x25] = 0;
		raw[0x26] = 0;
		raw[0x27] = 0;
		raw[0x28] = 0x16;
		raw[0x29] = 0;
		raw[CH_OFF_TX_CC] = 0;
		raw[CH_OFF_RX_GROUP] = 0;
		raw[CH_OFF_RX_CC] = 0;
		raw[0x2d] = 0;
		ogd_put_u16_le(raw + CH_OFF_CONTACT, 0);
		raw[0x30] = raw[0x31] = raw[0x32] = raw[0x33] = 0;
		raw[0x34] = raw[0x35] = raw[0x36] = 0;
		memset(&existing, 0, sizeof(existing));
	}

	ch_to_raw(raw, in);
	if (had) {
		if (existing.rx_tone == in->rx_tone)
			ogd_put_u16_le(raw + CH_OFF_RX_TONE, save_rx_tone);
		if (existing.tx_tone == in->tx_tone)
			ogd_put_u16_le(raw + CH_OFF_TX_TONE, save_tx_tone);
	}
	channel_enable(bp, idx, 1);
	return 0;
}
