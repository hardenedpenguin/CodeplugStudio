#include "codeplug.h"
#include "util.h"

#include <string.h>

#define CH_OFF_NAME     0x00
#define CH_OFF_BW       0x20
#define CH_OFF_SCAN     0x21
#define CH_OFF_TYPE     0x22
#define CH_OFF_RX_ONLY  0x24
#define CH_OFF_RX       0x27
#define CH_OFF_TX       0x2b
#define CH_OFF_POWER    0x30
#define CH_OFF_RX_TONE  0x34
#define CH_OFF_TX_TONE  0x37
#define CH_OFF_TS       0x3c
#define CH_OFF_CC       0x3d
#define CH_OFF_RX_GROUP 0x3e
#define CH_OFF_CONTACT  0x40

static uint32_t channel_addr(unsigned index)
{
	return GD73_CH_BANK + 2u + index * GD73_CH_SIZE;
}

static int channel_count(const struct gd73_image *img)
{
	const uint8_t *p = gd73_image_ptr(img, GD73_CH_BANK, 2);
	if (!p)
		return 0;
	return (int)gd_u16_le(p);
}

static void set_channel_count(struct gd73_image *img, int n)
{
	uint8_t *p = gd73_image_ptr_mut(img, GD73_CH_BANK, 2);
	if (p)
		gd_put_u16_le(p, (uint16_t)n);
}

static void ch_from_raw(const uint8_t *raw, int number, struct cps_channel *out)
{
	uint8_t ts, gl;
	uint16_t ci;

	memset(out, 0, sizeof(*out));
	out->number = number;
	gd_read_unicode(raw + CH_OFF_NAME, 16, out->name, sizeof(out->name));
	out->rx_hz = gd_u32_le(raw + CH_OFF_RX);
	out->tx_hz = gd_u32_le(raw + CH_OFF_TX);
	out->modulation = raw[CH_OFF_TYPE] ? 1 : 0; /* 0 FM, 1 DMR */
	/* cps: 0=wide 1=narrow; radio: 0=12.5 1=25 */
	out->bandwidth = raw[CH_OFF_BW] ? 0 : 1;
	out->tx_power = raw[CH_OFF_POWER] ? 1 : 0;
	out->rx_only = raw[CH_OFF_RX_ONLY] ? 1 : 0;
	out->scan_list = raw[CH_OFF_SCAN]; /* already index+1 / 0 */
	out->rx_tone = gd_decode_tone(raw + CH_OFF_RX_TONE);
	out->tx_tone = gd_decode_tone(raw + CH_OFF_TX_TONE);
	ts = raw[CH_OFF_TS];
	out->timeslot = (ts == 1 || ts == 3) ? 2 : 1;
	out->color_code = raw[CH_OFF_CC] & 0x0f;
	gl = raw[CH_OFF_RX_GROUP];
	out->rx_group = (gl >= 2) ? (int)(gl - 1) : 0; /* 1-based */
	ci = gd_u16_le(raw + CH_OFF_CONTACT);
	out->contact = ci > 0 ? (int)ci : 0;
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, const struct cps_channel *in)
{
	uint8_t save_ts = raw[CH_OFF_TS];
	uint8_t save_gl = raw[CH_OFF_RX_GROUP];

	gd_write_unicode(raw + CH_OFF_NAME, 16, in->name);
	gd_put_u32_le(raw + CH_OFF_RX, in->rx_hz);
	gd_put_u32_le(raw + CH_OFF_TX, in->tx_hz);
	raw[CH_OFF_TYPE] = in->modulation ? 1 : 0;
	raw[CH_OFF_BW] = in->bandwidth == 0 ? 1 : 0;
	raw[CH_OFF_POWER] = in->tx_power ? 1 : 0;
	raw[CH_OFF_RX_ONLY] = in->rx_only ? 1 : 0;
	raw[CH_OFF_SCAN] = (uint8_t)(in->scan_list & 0xff);
	gd_encode_tone(raw + CH_OFF_RX_TONE, in->rx_tone);
	gd_encode_tone(raw + CH_OFF_TX_TONE, in->tx_tone);
	/* Preserve DCDM bit (values 2/3) when toggling TS. */
	if (in->timeslot == 2)
		raw[CH_OFF_TS] = (save_ts == 2 || save_ts == 3) ? 3 : 1;
	else
		raw[CH_OFF_TS] = (save_ts == 2 || save_ts == 3) ? 2 : 0;
	raw[CH_OFF_CC] = in->color_code & 0x0f;
	if (in->rx_group > 0)
		raw[CH_OFF_RX_GROUP] = (uint8_t)(in->rx_group + 1);
	else
		raw[CH_OFF_RX_GROUP] = save_gl ? save_gl : 1;
	gd_put_u16_le(raw + CH_OFF_CONTACT,
		      in->contact > 0 ? (uint16_t)in->contact : 0);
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

int gd73_cp_list_channels(const struct gd73_image *img, struct cps_channel *out,
			  size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = channel_count(img);
	if (count < 0)
		return -1;
	if (count > (int)GD73_CH_MAX)
		count = (int)GD73_CH_MAX;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw =
			gd73_image_ptr(img, channel_addr((unsigned)i), GD73_CH_SIZE);
		if (!raw)
			continue;
		ch_from_raw(raw, i + 1, &out[n++]);
	}
	return n;
}

int gd73_cp_get_channel(const struct gd73_image *img, int number,
			struct cps_channel *out)
{
	const uint8_t *raw;
	int count;

	if (!img || !out || number < 1 || number > (int)GD73_CH_MAX)
		return -1;
	count = channel_count(img);
	if (number > count)
		return -1;
	raw = gd73_image_ptr(img, channel_addr((unsigned)(number - 1)), GD73_CH_SIZE);
	if (!raw)
		return -1;
	ch_from_raw(raw, number, out);
	return 0;
}

int gd73_cp_put_channel(struct gd73_image *img, const struct cps_channel *in)
{
	unsigned idx;
	uint32_t addr;
	uint8_t *raw;
	struct cps_channel existing;
	uint8_t save_rx[3], save_tx[3];
	int count, had;

	if (!img || !in || in->number < 1 || in->number > (int)GD73_CH_MAX)
		return -1;
	if (!img->have || !img->data)
		return -1;

	idx = (unsigned)(in->number - 1);
	addr = channel_addr(idx);
	raw = gd73_image_ptr_mut(img, addr, GD73_CH_SIZE);
	if (!raw)
		return -1;

	count = channel_count(img);
	had = in->number <= count;

	if (in->empty) {
		if (had && in->number == count)
			set_channel_count(img, count - 1);
		memset(raw, 0, GD73_CH_SIZE);
		return 0;
	}

	if (had) {
		ch_from_raw(raw, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
		memcpy(save_rx, raw + CH_OFF_RX_TONE, 3);
		memcpy(save_tx, raw + CH_OFF_TX_TONE, 3);
	} else {
		memset(raw, 0, GD73_CH_SIZE);
		raw[0x25] = 0x01; /* unknown default from qdmr layout */
		memset(&existing, 0, sizeof(existing));
	}

	ch_to_raw(raw, in);
	if (had) {
		if (existing.rx_tone == in->rx_tone)
			memcpy(raw + CH_OFF_RX_TONE, save_rx, 3);
		if (existing.tx_tone == in->tx_tone)
			memcpy(raw + CH_OFF_TX_TONE, save_tx, 3);
	}
	if (in->number > count)
		set_channel_count(img, in->number);
	return 0;
}
