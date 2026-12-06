#include "codeplug.h"
#include "util.h"

#include <string.h>

#define CH_OFF_INDEX   0x00
#define CH_OFF_TYPE    0x02
#define CH_OFF_POWER   0x03
#define CH_OFF_RX      0x04
#define CH_OFF_TX      0x08
#define CH_OFF_CONTACT 0x0c
#define CH_OFF_CC      0x10
#define CH_OFF_TS      0x11
#define CH_OFF_BW      0x19
#define CH_OFF_SCAN    0x1b
#define CH_OFF_RX_CODE 0x1c
#define CH_OFF_RX_TYPE 0x1e
#define CH_OFF_TX_CODE 0x20
#define CH_OFF_TX_TYPE 0x22
#define CH_OFF_RX_GROUP 0x2a

static uint32_t channel_addr(unsigned index)
{
	return DR_CH_BANK + 4u + index * DR_CH_SIZE;
}

static uint32_t channel_name_addr(unsigned index)
{
	return DR_CH_BANK + DR_CH_NAME_OFF + index * DR_CH_NAME_LEN;
}

static int channel_count(const struct dr_image *img)
{
	const uint8_t *p = dr_image_ptr(img, DR_CH_BANK, 2);
	if (!p)
		return 0;
	return (int)dr_u16_le(p);
}

static void set_channel_count(struct dr_image *img, int n)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_CH_BANK, 2);
	if (p)
		dr_put_u16_le(p, (uint16_t)n);
}

static void ch_from_raw(const uint8_t *raw, const uint8_t *name, int number,
			struct cps_channel *out)
{
	uint16_t ci;

	memset(out, 0, sizeof(*out));
	out->number = number;
	if (name)
		dr_read_ascii(name, DR_CH_NAME_LEN, out->name, sizeof(out->name));
	out->rx_hz = dr_u32_le(raw + CH_OFF_RX);
	out->tx_hz = dr_u32_le(raw + CH_OFF_TX);
	out->modulation = (raw[CH_OFF_TYPE] == 0x03) ? 1 : 0;
	out->tx_power = raw[CH_OFF_POWER] ? 1 : 0;
	/* cps: 0=wide 1=narrow; radio: 1=12.5 2=25 */
	out->bandwidth = (raw[CH_OFF_BW] == 0x02) ? 0 : 1;
	out->scan_list = raw[CH_OFF_SCAN];
	out->rx_tone = dr_decode_tone(dr_u16_le(raw + CH_OFF_RX_CODE),
				      raw[CH_OFF_RX_TYPE]);
	out->tx_tone = dr_decode_tone(dr_u16_le(raw + CH_OFF_TX_CODE),
				      raw[CH_OFF_TX_TYPE]);
	out->timeslot = (raw[CH_OFF_TS] == 2) ? 2 : 1;
	out->color_code = raw[CH_OFF_CC] & 0x0f;
	out->rx_group = raw[CH_OFF_RX_GROUP];
	ci = dr_u16_le(raw + CH_OFF_CONTACT);
	out->contact = ci > 0 ? (int)ci : 0;
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, uint8_t *name, const struct cps_channel *in)
{
	uint16_t code;
	uint8_t type;
	uint8_t save_rx_type = raw[CH_OFF_RX_TYPE];
	uint8_t save_tx_type = raw[CH_OFF_TX_TYPE];
	uint16_t save_rx_code = dr_u16_le(raw + CH_OFF_RX_CODE);
	uint16_t save_tx_code = dr_u16_le(raw + CH_OFF_TX_CODE);

	dr_put_u16_le(raw + CH_OFF_INDEX, (uint16_t)(in->number - 1));
	raw[CH_OFF_TYPE] = in->modulation ? 0x03 : 0x01;
	raw[CH_OFF_POWER] = in->tx_power ? 1 : 0;
	dr_put_u32_le(raw + CH_OFF_RX, in->rx_hz);
	dr_put_u32_le(raw + CH_OFF_TX, in->tx_hz);
	raw[CH_OFF_BW] = in->bandwidth == 0 ? 0x02 : 0x01;
	raw[CH_OFF_SCAN] = (uint8_t)(in->scan_list & 0xff);
	raw[CH_OFF_TS] = in->timeslot == 2 ? 2 : 1;
	raw[CH_OFF_CC] = in->color_code & 0x0f;
	raw[CH_OFF_RX_GROUP] = (uint8_t)(in->rx_group & 0xff);
	dr_put_u16_le(raw + CH_OFF_CONTACT,
		      in->contact > 0 ? (uint16_t)in->contact : 0);

	dr_encode_tone(&code, &type, in->rx_tone);
	if (in->rx_tone == 0 && save_rx_type == 2) {
		/* Preserve DCS when UI cleared CTCSS-only field. */
		dr_put_u16_le(raw + CH_OFF_RX_CODE, save_rx_code);
		raw[CH_OFF_RX_TYPE] = save_rx_type;
	} else {
		dr_put_u16_le(raw + CH_OFF_RX_CODE, code);
		raw[CH_OFF_RX_TYPE] = type;
	}
	dr_encode_tone(&code, &type, in->tx_tone);
	if (in->tx_tone == 0 && save_tx_type == 2) {
		dr_put_u16_le(raw + CH_OFF_TX_CODE, save_tx_code);
		raw[CH_OFF_TX_TYPE] = save_tx_type;
	} else {
		dr_put_u16_le(raw + CH_OFF_TX_CODE, code);
		raw[CH_OFF_TX_TYPE] = type;
	}

	if (name)
		dr_write_ascii(name, DR_CH_NAME_LEN, in->name);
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

int dr_cp_list_channels(const struct dr_image *img, struct cps_channel *out,
			size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = channel_count(img);
	if (count < 0)
		return -1;
	if (count > (int)DR_CH_MAX)
		count = (int)DR_CH_MAX;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw =
			dr_image_ptr(img, channel_addr((unsigned)i), DR_CH_SIZE);
		const uint8_t *name = dr_image_ptr(
			img, channel_name_addr((unsigned)i), DR_CH_NAME_LEN);
		if (!raw)
			continue;
		if (dr_u16_le(raw + CH_OFF_INDEX) == 0xffff)
			continue;
		ch_from_raw(raw, name, i + 1, &out[n++]);
	}
	return n;
}

int dr_cp_get_channel(const struct dr_image *img, int number,
		      struct cps_channel *out)
{
	const uint8_t *raw, *name;
	int count;

	if (!img || !out || number < 1 || number > (int)DR_CH_MAX)
		return -1;
	count = channel_count(img);
	if (number > count)
		return -1;
	raw = dr_image_ptr(img, channel_addr((unsigned)(number - 1)), DR_CH_SIZE);
	name = dr_image_ptr(img, channel_name_addr((unsigned)(number - 1)),
			    DR_CH_NAME_LEN);
	if (!raw)
		return -1;
	if (dr_u16_le(raw + CH_OFF_INDEX) == 0xffff)
		return -1;
	ch_from_raw(raw, name, number, out);
	return 0;
}

int dr_cp_put_channel(struct dr_image *img, const struct cps_channel *in)
{
	unsigned idx;
	uint8_t *raw, *name;
	struct cps_channel existing;
	int count, had;

	if (!img || !in || in->number < 1 || in->number > (int)DR_CH_MAX)
		return -1;
	if (!img->have || !img->data)
		return -1;

	idx = (unsigned)(in->number - 1);
	raw = dr_image_ptr_mut(img, channel_addr(idx), DR_CH_SIZE);
	name = dr_image_ptr_mut(img, channel_name_addr(idx), DR_CH_NAME_LEN);
	if (!raw || !name)
		return -1;

	count = channel_count(img);
	had = in->number <= count && dr_u16_le(raw + CH_OFF_INDEX) != 0xffff;

	if (in->empty) {
		memset(raw, 0, DR_CH_SIZE);
		dr_put_u16_le(raw + CH_OFF_INDEX, 0xffff);
		memset(name, 0, DR_CH_NAME_LEN);
		if (had && in->number == count)
			set_channel_count(img, count - 1);
		return 0;
	}

	if (had) {
		ch_from_raw(raw, name, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
	} else {
		memset(raw, 0, DR_CH_SIZE);
		memset(name, 0, DR_CH_NAME_LEN);
		memset(&existing, 0, sizeof(existing));
	}

	ch_to_raw(raw, name, in);
	if (in->number > count)
		set_channel_count(img, in->number);
	return 0;
}
