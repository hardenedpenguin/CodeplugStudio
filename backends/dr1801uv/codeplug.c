#include "codeplug.h"
#include "util.h"

#include <stdio.h>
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

/* ---------- contacts / zones / scan / RX groups (qdmr DR1801UV layouts) ---------- */

static uint32_t dr_u24_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

static void dr_put_u24_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
}

static int contact_count(const struct dr_image *img)
{
	const uint8_t *p = dr_image_ptr(img, DR_ADDR_CONTACT_BANK, 2);
	return p ? (int)dr_u16_le(p) : 0;
}

static void set_contact_count(struct dr_image *img, int n)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_CONTACT_BANK, 2);
	if (p)
		dr_put_u16_le(p, (uint16_t)n);
}

static void set_contact_first(struct dr_image *img, int slot0)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_CONTACT_BANK + 2, 2);
	if (p)
		dr_put_u16_le(p, (uint16_t)(slot0 + 1));
}

static uint8_t *contact_raw(struct dr_image *img, unsigned slot)
{
	return dr_image_ptr_mut(img,
				DR_ADDR_CONTACT_BANK + DR_CONTACT_DATA_OFF +
					slot * DR_CONTACT_SIZE,
				DR_CONTACT_SIZE);
}

static const uint8_t *contact_raw_c(const struct dr_image *img, unsigned slot)
{
	return dr_image_ptr(img,
			    DR_ADDR_CONTACT_BANK + DR_CONTACT_DATA_OFF +
				    slot * DR_CONTACT_SIZE,
			    DR_CONTACT_SIZE);
}

static int contact_valid(const uint8_t *raw)
{
	return raw && raw[0x02] != 0 && dr_u24_le(raw + 0x04) != 0 && raw[0x07] != 0;
}

static void contact_from_raw(const uint8_t *raw, int number, struct cps_contact *out)
{
	uint8_t len, t;

	memset(out, 0, sizeof(*out));
	out->number = number;
	len = raw[0x02];
	if (len > 16)
		len = 16;
	dr_read_ascii(raw + 0x08, len, out->name, sizeof(out->name));
	t = raw[0x07];
	/* CallType: 0x20 all, 0x40 private, 0x80 group */
	if (t == 0x80)
		out->type = 1;
	else if (t == 0x20)
		out->type = 2;
	else
		out->type = 0;
	out->id = (out->type == 2) ? 0xffffffu : dr_u24_le(raw + 0x04);
}

static void contact_rebuild_chain(struct dr_image *img, int count)
{
	int i;

	if (count < 1) {
		set_contact_count(img, 0);
		set_contact_first(img, -1);
		{
			uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_CONTACT_BANK + 2, 2);
			if (p)
				dr_put_u16_le(p, 0);
		}
		return;
	}
	set_contact_count(img, count);
	set_contact_first(img, 0);
	for (i = 0; i < count; i++) {
		uint8_t *raw = contact_raw(img, (unsigned)i);
		if (!raw)
			continue;
		if (i + 1 < count)
			dr_put_u16_le(raw + 0x00, (uint16_t)(i + 2)); /* successor slot+1 */
		else
			dr_put_u16_le(raw + 0x00, 0);
	}
}

int dr_cp_list_contacts(const struct dr_image *img, struct cps_contact *out,
			size_t cap)
{
	int count, n = 0, steps;
	unsigned slot;
	const uint8_t *bank;

	if (!img || !img->have || !out)
		return -1;
	count = contact_count(img);
	if (count < 1)
		return 0;
	if (count > DR_NUM_CONTACTS)
		count = DR_NUM_CONTACTS;
	bank = dr_image_ptr(img, DR_ADDR_CONTACT_BANK, 4);
	if (!bank)
		return -1;
	slot = dr_u16_le(bank + 2);
	if (slot == 0)
		return 0;
	slot -= 1;
	for (steps = 0; steps < count && (size_t)n < cap; steps++) {
		const uint8_t *raw = contact_raw_c(img, slot);
		uint16_t succ;

		if (!raw || !contact_valid(raw))
			break;
		contact_from_raw(raw, (int)slot + 1, &out[n++]);
		succ = dr_u16_le(raw + 0x00);
		if (!succ)
			break;
		slot = (unsigned)(succ - 1);
		if (slot >= DR_NUM_CONTACTS)
			break;
	}
	return n;
}

int dr_cp_put_contact(struct dr_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	uint8_t len;
	int count;

	if (!img || !in || in->number < 1 || in->number > DR_NUM_CONTACTS)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = contact_raw(img, (unsigned)(in->number - 1));
	if (!raw)
		return -1;

	count = contact_count(img);
	if (in->number <= count && contact_valid(raw)) {
		struct cps_contact existing;

		contact_from_raw(raw, in->number, &existing);
		if (existing.id == in->id && existing.type == in->type &&
		    strcmp(existing.name, in->name) == 0)
			return 0;
	}

	memset(raw, 0, DR_CONTACT_SIZE);
	len = 0;
	while (in->name[len] && len < 16)
		len++;
	raw[0x02] = len;
	dr_write_ascii(raw + 0x08, 16, in->name);
	if (in->type == 1) {
		raw[0x07] = 0x80; /* group */
		dr_put_u24_le(raw + 0x04, in->id);
	} else if (in->type == 2) {
		raw[0x07] = 0x20; /* all */
		dr_put_u24_le(raw + 0x04, 0xffffffu);
	} else {
		raw[0x07] = 0x40; /* private */
		dr_put_u24_le(raw + 0x04, in->id);
	}
	if (in->number > count)
		count = in->number;
	contact_rebuild_chain(img, count);
	return 0;
}

static int zone_count(const struct dr_image *img)
{
	const uint8_t *p = dr_image_ptr(img, DR_ADDR_ZONE_BANK, 1);
	return p ? (int)p[0] : 0;
}

static void set_zone_count(struct dr_image *img, int n)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_ZONE_BANK, 1);
	if (p)
		p[0] = (uint8_t)n;
}

static const uint8_t *zone_raw_c(const struct dr_image *img, unsigned idx)
{
	return dr_image_ptr(img,
			    DR_ADDR_ZONE_BANK + DR_ZONE_DATA_OFF + idx * DR_ZONE_SIZE,
			    DR_ZONE_SIZE);
}

static uint8_t *zone_raw(struct dr_image *img, unsigned idx)
{
	return dr_image_ptr_mut(img,
				DR_ADDR_ZONE_BANK + DR_ZONE_DATA_OFF + idx * DR_ZONE_SIZE,
				DR_ZONE_SIZE);
}

static int zone_valid(const uint8_t *raw)
{
	return raw && raw[0x20] != 0 && raw[0x22] != 0;
}

static void zone_collect(const uint8_t *raw, int number, struct cps_zone *out)
{
	unsigned nent, namelen;

	memset(out, 0, sizeof(*out));
	out->number = number;
	namelen = raw[0x20];
	if (namelen > 32)
		namelen = 32;
	dr_read_ascii(raw, namelen, out->name, sizeof(out->name));
	nent = raw[0x22];
	if (nent > DR_ZONE_MEMBERS)
		nent = DR_ZONE_MEMBERS;
	for (unsigned i = 0; i < nent && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
		/* stored = 0-based channel index */
		uint16_t v = dr_u16_le(raw + 0x28 + i * 2);
		out->channels[out->nchannels++] = (int)v + 1;
	}
}

int dr_cp_list_zones(const struct dr_image *img, struct cps_zone *out, size_t cap)
{
	int count, n = 0, found = 0;

	if (!img || !img->have || !out)
		return -1;
	count = zone_count(img);
	if (count > DR_NUM_ZONES)
		count = DR_NUM_ZONES;
	for (unsigned i = 0; i < DR_NUM_ZONES && found < count && (size_t)n < cap; i++) {
		const uint8_t *raw = zone_raw_c(img, i);
		if (!zone_valid(raw))
			continue;
		found++;
		zone_collect(raw, (int)i + 1, &out[n++]);
	}
	return n;
}

int dr_cp_get_zone(const struct dr_image *img, int number, struct cps_zone *out)
{
	const uint8_t *raw;

	if (!img || !out || number < 1 || number > DR_NUM_ZONES)
		return -1;
	raw = zone_raw_c(img, (unsigned)(number - 1));
	if (!zone_valid(raw))
		return -1;
	zone_collect(raw, number, out);
	return 0;
}

int dr_cp_put_zone(struct dr_image *img, const struct cps_zone *in)
{
	uint8_t *raw;
	int count, m;
	size_t namelen = 0;

	if (!img || !in || in->number < 1 || in->number > DR_NUM_ZONES)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = zone_raw(img, (unsigned)(in->number - 1));
	if (!raw)
		return -1;
	memset(raw, 0, DR_ZONE_SIZE);
	while (in->name[namelen] && namelen < 32)
		namelen++;
	raw[0x20] = (uint8_t)namelen;
	dr_write_ascii(raw, 32, in->name);
	m = 0;
	for (int i = 0; i < in->nchannels && m < DR_ZONE_MEMBERS; i++) {
		if (in->channels[i] < 1)
			continue;
		dr_put_u16_le(raw + 0x28 + m * 2, (uint16_t)(in->channels[i] - 1));
		m++;
	}
	raw[0x22] = (uint8_t)m;
	dr_put_u16_le(raw + 0x24, (uint16_t)(in->number - 1)); /* zone index */
	count = zone_count(img);
	if (in->number > count)
		set_zone_count(img, in->number);
	return 0;
}

static int scan_count(const struct dr_image *img)
{
	const uint8_t *p = dr_image_ptr(img, DR_ADDR_SCAN_BANK, 1);
	return p ? (int)p[0] : 0;
}

static void set_scan_count(struct dr_image *img, int n)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_SCAN_BANK, 1);
	if (p)
		p[0] = (uint8_t)n;
}

static const uint8_t *scan_raw_c(const struct dr_image *img, unsigned idx)
{
	return dr_image_ptr(img,
			    DR_ADDR_SCAN_BANK + DR_SCAN_DATA_OFF + idx * DR_SCAN_SIZE,
			    DR_SCAN_SIZE);
}

static uint8_t *scan_raw(struct dr_image *img, unsigned idx)
{
	return dr_image_ptr_mut(img,
				DR_ADDR_SCAN_BANK + DR_SCAN_DATA_OFF + idx * DR_SCAN_SIZE,
				DR_SCAN_SIZE);
}

static int scan_valid(const uint8_t *raw)
{
	return raw && raw[0x00] != 0;
}

int dr_cp_list_scan_lists(const struct dr_image *img, struct cps_scan_list *out,
			  size_t cap)
{
	int count, n = 0, found = 0;

	if (!img || !img->have || !out)
		return -1;
	count = scan_count(img);
	if (count > DR_NUM_SCAN)
		count = DR_NUM_SCAN;
	for (unsigned i = 0; i < DR_NUM_SCAN && found < count && (size_t)n < cap; i++) {
		const uint8_t *raw = scan_raw_c(img, i);
		unsigned mcount;

		if (!scan_valid(raw))
			continue;
		found++;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		dr_read_ascii(raw + 0x10, 32, out[n].name, sizeof(out[n].name));
		mcount = raw[0x01];
		if (mcount > DR_SCAN_MEMBERS)
			mcount = DR_SCAN_MEMBERS;
		for (unsigned m = 0; m < mcount && out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t v = dr_u16_le(raw + 0x30 + m * 2);
			out[n].members[out[n].nmembers++] = (int)v + 1;
		}
		n++;
	}
	return n;
}

int dr_cp_put_scan_list(struct dr_image *img, const struct cps_scan_list *in)
{
	uint8_t *raw;
	int count, m;
	int existed;
	uint8_t save_pri[0x10];

	if (!img || !in || in->number < 1 || in->number > DR_NUM_SCAN)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = scan_raw(img, (unsigned)(in->number - 1));
	if (!raw)
		return -1;
	count = scan_count(img);
	existed = in->number <= count && scan_valid(raw);
	if (existed)
		memcpy(save_pri, raw + 0x02, sizeof(save_pri));
	memset(raw, 0, DR_SCAN_SIZE);
	if (existed)
		memcpy(raw + 0x02, save_pri, sizeof(save_pri));
	raw[0x00] = (uint8_t)in->number; /* index+1 */
	dr_write_ascii(raw + 0x10, 32, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < DR_SCAN_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		dr_put_u16_le(raw + 0x30 + m * 2, (uint16_t)(in->members[i] - 1));
		m++;
	}
	raw[0x01] = (uint8_t)m;
	if (in->number > count)
		set_scan_count(img, in->number);
	return 0;
}

static int rxg_count(const struct dr_image *img)
{
	const uint8_t *p = dr_image_ptr(img, DR_ADDR_RXG_BANK, 1);
	return p ? (int)p[0] : 0;
}

static void set_rxg_count(struct dr_image *img, int n)
{
	uint8_t *p = dr_image_ptr_mut(img, DR_ADDR_RXG_BANK, 1);
	if (p)
		p[0] = (uint8_t)n;
}

static const uint8_t *rxg_raw_c(const struct dr_image *img, unsigned idx)
{
	return dr_image_ptr(img,
			    DR_ADDR_RXG_BANK + DR_RXG_DATA_OFF + idx * DR_RXG_SIZE,
			    DR_RXG_SIZE);
}

static uint8_t *rxg_raw(struct dr_image *img, unsigned idx)
{
	return dr_image_ptr_mut(img,
				DR_ADDR_RXG_BANK + DR_RXG_DATA_OFF + idx * DR_RXG_SIZE,
				DR_RXG_SIZE);
}

static int rxg_valid(const uint8_t *raw)
{
	return raw && dr_u16_le(raw + 0x02) != 0;
}

int dr_cp_list_rx_groups(const struct dr_image *img, struct cps_rx_group *out,
			 size_t cap)
{
	int count, n = 0, found = 0;

	if (!img || !img->have || !out)
		return -1;
	count = rxg_count(img);
	if (count > DR_NUM_RX_GROUPS)
		count = DR_NUM_RX_GROUPS;
	for (unsigned i = 0; i < DR_NUM_RX_GROUPS && found < count && (size_t)n < cap;
	     i++) {
		const uint8_t *raw = rxg_raw_c(img, i);
		unsigned mcount;

		if (!rxg_valid(raw))
			continue;
		found++;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		/* No name in element — synthetic like qdmr. */
		snprintf(out[n].name, sizeof(out[n].name), "Group List %u", i + 1);
		mcount = dr_u16_le(raw + 0x00);
		if (mcount > DR_RXG_MEMBERS)
			mcount = DR_RXG_MEMBERS;
		for (unsigned m = 0; m < mcount && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint16_t v = dr_u16_le(raw + 0x04 + m * 2);
			if (!v)
				continue;
			out[n].members[out[n].nmembers++] = (int)v; /* 1-based contact */
		}
		n++;
	}
	return n;
}

int dr_cp_put_rx_group(struct dr_image *img, const struct cps_rx_group *in)
{
	uint8_t *raw;
	int count, m;

	if (!img || !in || in->number < 1 || in->number > DR_NUM_RX_GROUPS)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = rxg_raw(img, (unsigned)(in->number - 1));
	if (!raw)
		return -1;
	memset(raw, 0, DR_RXG_SIZE);
	dr_put_u16_le(raw + 0x02, (uint16_t)in->number); /* index+1 */
	m = 0;
	for (int i = 0; i < in->nmembers && m < DR_RXG_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		dr_put_u16_le(raw + 0x04 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	dr_put_u16_le(raw + 0x00, (uint16_t)m);
	count = rxg_count(img);
	if (in->number > count)
		set_rxg_count(img, in->number);
	return 0;
}
