#include "codeplug.h"
#include "util.h"

#include <stdio.h>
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

/* ---------- contacts / zones / scan / RX groups (qdmr GD73 layouts) ---------- */

static int bank_u8_count(const struct gd73_image *img, uint32_t addr)
{
	const uint8_t *p = gd73_image_ptr(img, addr, 1);
	return p ? (int)p[0] : 0;
}

static void bank_set_u8_count(struct gd73_image *img, uint32_t addr, int n)
{
	uint8_t *p = gd73_image_ptr_mut(img, addr, 1);
	if (p)
		p[0] = (uint8_t)n;
}

static int bank_u16_count(const struct gd73_image *img, uint32_t addr)
{
	const uint8_t *p = gd73_image_ptr(img, addr, 2);
	return p ? (int)gd_u16_le(p) : 0;
}

static void bank_set_u16_count(struct gd73_image *img, uint32_t addr, int n)
{
	uint8_t *p = gd73_image_ptr_mut(img, addr, 2);
	if (p)
		gd_put_u16_le(p, (uint16_t)n);
}

static int contact_valid(const uint8_t *raw)
{
	char name[32];

	gd_read_unicode(raw, 16, name, sizeof(name));
	return name[0] != '\0';
}

static void contact_from_raw(const uint8_t *raw, int number, struct cps_contact *out)
{
	uint8_t t;

	memset(out, 0, sizeof(*out));
	out->number = number;
	gd_read_unicode(raw, 16, out->name, sizeof(out->name));
	out->id = gd_u32_le(raw + 0x21);
	t = raw[0x20];
	if (t == 0)
		out->type = 1; /* group */
	else if (t == 2)
		out->type = 2; /* all */
	else
		out->type = 0; /* private */
}

int gd73_cp_list_contacts(const struct gd73_image *img, struct cps_contact *out,
			  size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = bank_u16_count(img, GD73_ADDR_CONTACTS);
	if (count < 0)
		return -1;
	if (count > GD73_NUM_CONTACTS)
		count = GD73_NUM_CONTACTS;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw = gd73_image_ptr(
			img,
			GD73_ADDR_CONTACTS + GD73_CONTACT_DATA_OFF +
				(uint32_t)i * GD73_CONTACT_SIZE,
			GD73_CONTACT_SIZE);
		if (!raw || !contact_valid(raw))
			continue;
		contact_from_raw(raw, i + 1, &out[n++]);
	}
	return n;
}

int gd73_cp_put_contact(struct gd73_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	int count;

	if (!img || !in || in->number < 1 || in->number > GD73_NUM_CONTACTS)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = gd73_image_ptr_mut(img,
				 GD73_ADDR_CONTACTS + GD73_CONTACT_DATA_OFF +
					 (uint32_t)(in->number - 1) * GD73_CONTACT_SIZE,
				 GD73_CONTACT_SIZE);
	if (!raw)
		return -1;

	count = bank_u16_count(img, GD73_ADDR_CONTACTS);
	if (in->number <= count && contact_valid(raw)) {
		struct cps_contact existing;

		contact_from_raw(raw, in->number, &existing);
		if (existing.id == in->id && existing.type == in->type &&
		    strcmp(existing.name, in->name) == 0)
			return 0;
	}

	memset(raw, 0, GD73_CONTACT_SIZE);
	gd_write_unicode(raw, 16, in->name);
	if (in->type == 1)
		raw[0x20] = 0;
	else if (in->type == 2)
		raw[0x20] = 2;
	else
		raw[0x20] = 1;
	gd_put_u32_le(raw + 0x21, in->id);
	if (in->number > count)
		bank_set_u16_count(img, GD73_ADDR_CONTACTS, in->number);
	return 0;
}

static void zone_collect(const uint8_t *raw, int number, struct cps_zone *out)
{
	unsigned cnt;

	memset(out, 0, sizeof(*out));
	out->number = number;
	gd_read_unicode(raw, 8, out->name, sizeof(out->name));
	cnt = raw[0x10];
	if (cnt > GD73_ZONE_MEMBERS)
		cnt = GD73_ZONE_MEMBERS;
	for (unsigned i = 0; i < cnt && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
		uint16_t v = gd_u16_le(raw + 0x11 + i * 2);
		if (!v)
			continue;
		out->channels[out->nchannels++] = (int)v; /* 1-based channel */
	}
}

int gd73_cp_list_zones(const struct gd73_image *img, struct cps_zone *out,
		       size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = bank_u8_count(img, GD73_ADDR_ZONE_BANK);
	if (count > GD73_NUM_ZONES)
		count = GD73_NUM_ZONES;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw = gd73_image_ptr(
			img, GD73_ADDR_ZONE_BANK + 1u + (uint32_t)i * GD73_ZONE_SIZE,
			GD73_ZONE_SIZE);
		char name[32];

		if (!raw)
			continue;
		gd_read_unicode(raw, 8, name, sizeof(name));
		if (!name[0])
			continue;
		zone_collect(raw, i + 1, &out[n++]);
	}
	return n;
}

int gd73_cp_get_zone(const struct gd73_image *img, int number, struct cps_zone *out)
{
	const uint8_t *raw;
	int count;
	char name[32];

	if (!img || !out || number < 1 || number > GD73_NUM_ZONES)
		return -1;
	count = bank_u8_count(img, GD73_ADDR_ZONE_BANK);
	if (number > count)
		return -1;
	raw = gd73_image_ptr(img,
			     GD73_ADDR_ZONE_BANK + 1u +
				     (uint32_t)(number - 1) * GD73_ZONE_SIZE,
			     GD73_ZONE_SIZE);
	if (!raw)
		return -1;
	gd_read_unicode(raw, 8, name, sizeof(name));
	if (!name[0])
		return -1;
	zone_collect(raw, number, out);
	return 0;
}

int gd73_cp_put_zone(struct gd73_image *img, const struct cps_zone *in)
{
	uint8_t *raw;
	int count, m;

	if (!img || !in || in->number < 1 || in->number > GD73_NUM_ZONES)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = gd73_image_ptr_mut(img,
				 GD73_ADDR_ZONE_BANK + 1u +
					 (uint32_t)(in->number - 1) * GD73_ZONE_SIZE,
				 GD73_ZONE_SIZE);
	if (!raw)
		return -1;
	memset(raw, 0, GD73_ZONE_SIZE);
	gd_write_unicode(raw, 8, in->name);
	m = 0;
	for (int i = 0; i < in->nchannels && m < GD73_ZONE_MEMBERS; i++) {
		if (in->channels[i] < 1)
			continue;
		gd_put_u16_le(raw + 0x11 + m * 2, (uint16_t)in->channels[i]);
		m++;
	}
	raw[0x10] = (uint8_t)m;
	count = bank_u8_count(img, GD73_ADDR_ZONE_BANK);
	if (in->number > count)
		bank_set_u8_count(img, GD73_ADDR_ZONE_BANK, in->number);
	return 0;
}

int gd73_cp_list_scan_lists(const struct gd73_image *img,
			    struct cps_scan_list *out, size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = bank_u8_count(img, GD73_ADDR_SCAN_BANK);
	if (count > GD73_NUM_SCAN)
		count = GD73_NUM_SCAN;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw = gd73_image_ptr(
			img,
			GD73_ADDR_SCAN_BANK + GD73_SCAN_DATA_OFF +
				(uint32_t)i * GD73_SCAN_SIZE,
			GD73_SCAN_SIZE);
		char name[32];
		unsigned mcount;

		if (!raw)
			continue;
		gd_read_unicode(raw, 8, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		mcount = raw[0x10];
		if (mcount > GD73_SCAN_MEMBERS)
			mcount = GD73_SCAN_MEMBERS;
		for (unsigned m = 0; m < mcount && out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t v = gd_u16_le(raw + 0x11 + m * 2);
			if (!v)
				continue;
			out[n].members[out[n].nmembers++] = (int)v;
		}
		n++;
	}
	return n;
}

int gd73_cp_put_scan_list(struct gd73_image *img, const struct cps_scan_list *in)
{
	uint8_t *raw;
	int count, m;
	int existed;

	if (!img || !in || in->number < 1 || in->number > GD73_NUM_SCAN)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = gd73_image_ptr_mut(img,
				 GD73_ADDR_SCAN_BANK + GD73_SCAN_DATA_OFF +
					 (uint32_t)(in->number - 1) * GD73_SCAN_SIZE,
				 GD73_SCAN_SIZE);
	if (!raw)
		return -1;

	count = bank_u8_count(img, GD73_ADDR_SCAN_BANK);
	existed = in->number <= count;
	if (!existed) {
		memset(raw, 0, GD73_SCAN_SIZE);
		/* Defaults similar to qdmr clear: hold times etc. left 0. */
	} else {
		/* Preserve priority/revert/hold bytes @0x51.. */
		uint8_t save[0x5f - 0x51];

		memcpy(save, raw + 0x51, sizeof(save));
		memset(raw, 0, 0x51);
		memcpy(raw + 0x51, save, sizeof(save));
	}
	gd_write_unicode(raw, 8, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < GD73_SCAN_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		gd_put_u16_le(raw + 0x11 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	raw[0x10] = (uint8_t)m;
	if (in->number > count)
		bank_set_u8_count(img, GD73_ADDR_SCAN_BANK, in->number);
	return 0;
}

int gd73_cp_list_rx_groups(const struct gd73_image *img, struct cps_rx_group *out,
			   size_t cap)
{
	int count, n = 0;

	if (!img || !img->have || !out)
		return -1;
	count = bank_u8_count(img, GD73_ADDR_RXG_BANK);
	if (count > GD73_NUM_RX_GROUPS)
		count = GD73_NUM_RX_GROUPS;
	for (int i = 0; i < count && (size_t)n < cap; i++) {
		const uint8_t *raw = gd73_image_ptr(
			img, GD73_ADDR_RXG_BANK + 1u + (uint32_t)i * GD73_RXG_SIZE,
			GD73_RXG_SIZE);
		char name[32];
		unsigned mcount;

		if (!raw)
			continue;
		gd_read_unicode(raw, 8, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		mcount = raw[0x10];
		if (mcount > GD73_RXG_MEMBERS)
			mcount = GD73_RXG_MEMBERS;
		for (unsigned m = 0; m < mcount && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint16_t v = gd_u16_le(raw + 0x11 + m * 2);
			if (!v)
				continue;
			out[n].members[out[n].nmembers++] = (int)v; /* 1-based contact */
		}
		n++;
	}
	return n;
}

int gd73_cp_put_rx_group(struct gd73_image *img, const struct cps_rx_group *in)
{
	uint8_t *raw;
	int count, m;

	if (!img || !in || in->number < 1 || in->number > GD73_NUM_RX_GROUPS)
		return -1;
	if (!img->have || !img->data)
		return -1;
	raw = gd73_image_ptr_mut(img,
				 GD73_ADDR_RXG_BANK + 1u +
					 (uint32_t)(in->number - 1) * GD73_RXG_SIZE,
				 GD73_RXG_SIZE);
	if (!raw)
		return -1;
	memset(raw, 0, GD73_RXG_SIZE);
	gd_write_unicode(raw, 8, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < GD73_RXG_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		gd_put_u16_le(raw + 0x11 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	raw[0x10] = (uint8_t)m;
	count = bank_u8_count(img, GD73_ADDR_RXG_BANK);
	if (in->number > count)
		bank_set_u8_count(img, GD73_ADDR_RXG_BANK, in->number);
	return 0;
}
