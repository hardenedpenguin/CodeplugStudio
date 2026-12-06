#include "codeplug.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

/* Channel element offsets (RadioddityCodeplug::ChannelElement). */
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

static uint32_t bank_addr(unsigned bank)
{
	if (bank == 0)
		return RD_ADDR_CHANNEL_BANK0;
	return RD_ADDR_CHANNEL_BANK1 + (bank - 1) * RD_CHANNEL_BANK_SIZE;
}

static int channel_enabled(const uint8_t *bank, unsigned idx)
{
	return rd_bit_get(bank, idx / 8, idx % 8);
}

static void channel_enable(uint8_t *bank, unsigned idx, int on)
{
	rd_bit_set(bank, idx / 8, idx % 8, on);
}

static uint8_t *channel_raw(uint8_t *bank, unsigned idx)
{
	return bank + 0x10 + idx * RD_CHANNEL_SIZE;
}

static const uint8_t *channel_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + 0x10 + idx * RD_CHANNEL_SIZE;
}

static void ch_from_raw(const uint8_t *raw, int number, struct cps_channel *out)
{
	memset(out, 0, sizeof(*out));
	out->number = number;
	rd_read_ascii(raw + CH_OFF_NAME, 16, out->name, sizeof(out->name));
	out->rx_hz = rd_bcd8_le_get(raw + CH_OFF_RX) * 10u;
	out->tx_hz = rd_bcd8_le_get(raw + CH_OFF_TX) * 10u;
	out->modulation = (raw[CH_OFF_MODE] == 1) ? 1 : 0; /* 0 FM, 1 DMR */
	out->rx_tone = rd_decode_tone(rd_u16_le(raw + CH_OFF_RX_TONE));
	out->tx_tone = rd_decode_tone(rd_u16_le(raw + CH_OFF_TX_TONE));
	out->scan_list = raw[CH_OFF_SCAN];
	out->color_code = raw[CH_OFF_TX_CC] & 0x0f;
	out->rx_group = raw[CH_OFF_RX_GROUP];
	{
		uint16_t ci = rd_u16_le(raw + CH_OFF_CONTACT);
		out->contact = ci > 0 ? (int)ci : 0;
	}
	out->timeslot = rd_bit_get(raw, 0x31, 6) ? 2 : 1;
	out->rx_only = (uint8_t)rd_bit_get(raw, 0x33, 2);
	out->bandwidth = rd_bit_get(raw, 0x33, 1) ? 0 : 1; /* 0 wide, 1 narrow */
	out->tx_power = (uint8_t)rd_bit_get(raw, 0x33, 7); /* 0 low, 1 high */
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, const struct cps_channel *in)
{
	/*
	 * Preserve unmodeled bytes: only overwrite fields we model.
	 * Caller clears/initializes new records before first write.
	 */
	rd_write_ascii(raw + CH_OFF_NAME, 16, in->name);
	rd_bcd8_le_set(raw + CH_OFF_RX, in->rx_hz / 10u);
	rd_bcd8_le_set(raw + CH_OFF_TX, in->tx_hz / 10u);
	raw[CH_OFF_MODE] = in->modulation ? 1 : 0;
	raw[CH_OFF_SCAN] = (uint8_t)(in->scan_list & 0xff);
	rd_put_u16_le(raw + CH_OFF_RX_TONE, rd_encode_tone(in->rx_tone));
	rd_put_u16_le(raw + CH_OFF_TX_TONE, rd_encode_tone(in->tx_tone));
	raw[CH_OFF_TX_CC] = in->color_code & 0x0f;
	raw[CH_OFF_RX_CC] = in->color_code & 0x0f;
	raw[CH_OFF_RX_GROUP] = (uint8_t)(in->rx_group & 0xff);
	rd_put_u16_le(raw + CH_OFF_CONTACT,
		      in->contact > 0 ? (uint16_t)in->contact : 0);
	rd_bit_set(raw, 0x31, 6, in->timeslot == 2);
	rd_bit_set(raw, 0x33, 2, in->rx_only != 0);
	rd_bit_set(raw, 0x33, 1, in->bandwidth == 0); /* wide */
	rd_bit_set(raw, 0x33, 7, in->tx_power != 0);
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
	if (number < 1 || number > RD_NUM_CHANNELS)
		return -1;
	*bank = (unsigned)(number - 1) / 128u;
	*idx = (unsigned)(number - 1) % 128u;
	return 0;
}

int rd_cp_list_channels(const struct rd_image *img, struct cps_channel *out,
			size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	for (unsigned b = 0; b < RD_NUM_CHANNEL_BANKS && (size_t)n < cap; b++) {
		const uint8_t *bank =
			rd_image_ptr(img, bank_addr(b), RD_CHANNEL_BANK_SIZE);
		if (!bank)
			continue;
		for (unsigned i = 0; i < 128 && (size_t)n < cap; i++) {
			if (!channel_enabled(bank, i))
				continue;
			ch_from_raw(channel_raw_c(bank, i), (int)(b * 128u + i + 1),
				    &out[n++]);
		}
	}
	return n;
}

int rd_cp_get_channel(const struct rd_image *img, int number,
		      struct cps_channel *out)
{
	unsigned bank, idx;
	const uint8_t *bp;

	if (!img || !out || split_number(number, &bank, &idx) != 0)
		return -1;
	bp = rd_image_ptr(img, bank_addr(bank), RD_CHANNEL_BANK_SIZE);
	if (!bp || !channel_enabled(bp, idx))
		return -1;
	ch_from_raw(channel_raw_c(bp, idx), number, out);
	return 0;
}

int rd_cp_put_channel(struct rd_image *img, const struct cps_channel *in)
{
	unsigned bank, idx;
	uint8_t *bp;
	uint8_t *raw;
	struct cps_channel existing;
	uint16_t save_rx_tone = 0, save_tx_tone = 0;
	int had;

	if (!img || !in || split_number(in->number, &bank, &idx) != 0)
		return -1;
	if (rd_image_alloc(img) != 0)
		return -1;
	bp = rd_image_ptr_mut(img, bank_addr(bank), RD_CHANNEL_BANK_SIZE);
	if (!bp)
		return -1;
	raw = channel_raw(bp, idx);
	had = channel_enabled(bp, idx);

	/* UI currently does not delete via empty; honor it if a caller does. */
	if (in->empty) {
		if (had)
			channel_enable(bp, idx, 0);
		return 0;
	}

	if (had) {
		ch_from_raw(raw, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
		/*
		 * DCS is not modeled in cps_channel (decodes as 0). Preserve
		 * raw tone words when the UI tone values are unchanged.
		 */
		save_rx_tone = rd_u16_le(raw + CH_OFF_RX_TONE);
		save_tx_tone = rd_u16_le(raw + CH_OFF_TX_TONE);
	} else {
		/* Radioddity ChannelElement::clear() defaults. */
		memset(raw, 0xff, RD_CHANNEL_SIZE);
		rd_write_ascii(raw + CH_OFF_NAME, 16, "");
		rd_bcd8_le_set(raw + CH_OFF_RX, 0);
		rd_bcd8_le_set(raw + CH_OFF_TX, 0);
		raw[CH_OFF_MODE] = 0;
		raw[0x19] = 0;
		raw[0x1a] = 0;
		raw[0x1b] = 0; /* TOT off */
		raw[0x1c] = 0;
		raw[0x1d] = 0; /* admit always */
		raw[0x1e] = 0x50;
		raw[CH_OFF_SCAN] = 0;
		rd_put_u16_le(raw + CH_OFF_RX_TONE, 0xffff);
		rd_put_u16_le(raw + CH_OFF_TX_TONE, 0xffff);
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
		rd_put_u16_le(raw + CH_OFF_CONTACT, 0);
		raw[0x30] = raw[0x31] = raw[0x32] = raw[0x33] = 0;
		raw[0x34] = raw[0x35] = raw[0x36] = 0;
		memset(&existing, 0, sizeof(existing));
	}

	ch_to_raw(raw, in);
	if (had) {
		if (existing.rx_tone == in->rx_tone)
			rd_put_u16_le(raw + CH_OFF_RX_TONE, save_rx_tone);
		if (existing.tx_tone == in->tx_tone)
			rd_put_u16_le(raw + CH_OFF_TX_TONE, save_tx_tone);
	}
	channel_enable(bp, idx, 1);
	return 0;
}

/* ---------- contacts / zones / scan / RX groups (qdmr Radioddity layouts) ---------- */

static int rd_num_contacts(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_NUM_CONTACTS_RD5R
					   : RD_NUM_CONTACTS_GD77;
}

static uint32_t rd_addr_contacts(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_ADDR_CONTACTS_RD5R
					   : RD_ADDR_CONTACTS_GD77;
}

static int rd_num_scan(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_NUM_SCAN_RD5R : RD_NUM_SCAN_GD77;
}

static uint32_t rd_addr_scan(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_ADDR_SCAN_RD5R : RD_ADDR_SCAN_GD77;
}

static uint32_t rd_scan_bank_size(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_SCAN_BANK_RD5R : RD_SCAN_BANK_GD77;
}

static uint32_t rd_rxg_size(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_RXG_SIZE_RD5R : RD_RXG_SIZE_GD77;
}

static int rd_rxg_members(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_RXG_MEMBERS_RD5R
					   : RD_RXG_MEMBERS_GD77;
}

static uint32_t rd_rxg_bank_size(const struct rd_image *img)
{
	return img->model == RD_MODEL_RD5R ? RD_RXG_BANK_RD5R : RD_RXG_BANK_GD77;
}

static int contact_valid(const struct rd_image *img, const uint8_t *raw)
{
	char name[32];

	rd_read_ascii(raw, 16, name, sizeof(name));
	if (!name[0])
		return 0;
	/* GD-77 also requires validFlag @0x17 != 0. */
	if (img->model != RD_MODEL_RD5R && raw[0x17] == 0)
		return 0;
	return 1;
}

static void contact_from_raw(const uint8_t *raw, int number, struct cps_contact *out)
{
	uint8_t t;

	memset(out, 0, sizeof(*out));
	out->number = number;
	rd_read_ascii(raw, 16, out->name, sizeof(out->name));
	out->id = rd_bcd8_be_get(raw + 0x10);
	t = raw[0x14];
	/* radio: 0=group 1=private 2=all → cps: 0=private 1=group 2=all */
	if (t == 0)
		out->type = 1;
	else if (t == 2)
		out->type = 2;
	else
		out->type = 0;
}

int rd_cp_list_contacts(const struct rd_image *img, struct cps_contact *out,
			size_t cap)
{
	int n = 0;
	int nct;
	uint32_t base;

	if (!img || !img->have || !out)
		return -1;
	nct = rd_num_contacts(img);
	base = rd_addr_contacts(img);
	for (int i = 0; i < nct && (size_t)n < cap; i++) {
		const uint8_t *raw =
			rd_image_ptr(img, base + (uint32_t)i * RD_CONTACT_SIZE,
				     RD_CONTACT_SIZE);
		if (!raw || !contact_valid(img, raw))
			continue;
		contact_from_raw(raw, i + 1, &out[n++]);
	}
	return n;
}

int rd_cp_put_contact(struct rd_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	int nct;
	uint32_t base;

	if (!img || !in)
		return -1;
	nct = rd_num_contacts(img);
	if (in->number < 1 || in->number > nct)
		return -1;
	if (rd_image_alloc(img) != 0)
		return -1;
	base = rd_addr_contacts(img);
	raw = rd_image_ptr_mut(img,
			       base + (uint32_t)(in->number - 1) * RD_CONTACT_SIZE,
			       RD_CONTACT_SIZE);
	if (!raw)
		return -1;

	if (contact_valid(img, raw)) {
		struct cps_contact existing;

		contact_from_raw(raw, in->number, &existing);
		if (existing.id == in->id && existing.type == in->type &&
		    strcmp(existing.name, in->name) == 0)
			return 0;
	}

	memset(raw, 0, RD_CONTACT_SIZE);
	rd_write_ascii(raw, 16, in->name);
	rd_bcd8_be_set(raw + 0x10, in->id);
	if (in->type == 1)
		raw[0x14] = 0; /* group */
	else if (in->type == 2)
		raw[0x14] = 2; /* all */
	else
		raw[0x14] = 1; /* private */
	raw[0x15] = 0; /* ring off */
	raw[0x16] = 0; /* ring style */
	raw[0x17] = 0xff; /* GD-77 valid flag; harmless on RD-5R */
	return 0;
}

static int zone_enabled(const uint8_t *bank, unsigned idx)
{
	return rd_bit_get(bank, RD_ZONE_BITMAP_OFF + idx / 8u, idx % 8u);
}

static void zone_enable(uint8_t *bank, unsigned idx, int on)
{
	rd_bit_set(bank, RD_ZONE_BITMAP_OFF + idx / 8u, idx % 8u, on);
}

static const uint8_t *zone_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + RD_ZONE_DATA_OFF + idx * RD_ZONE_SIZE;
}

static uint8_t *zone_raw(uint8_t *bank, unsigned idx)
{
	return bank + RD_ZONE_DATA_OFF + idx * RD_ZONE_SIZE;
}

static int zone_valid(const uint8_t *raw)
{
	char name[32];

	rd_read_ascii(raw, 16, name, sizeof(name));
	return name[0] != '\0';
}

static void zone_collect(const uint8_t *raw, int number, struct cps_zone *out)
{
	memset(out, 0, sizeof(*out));
	out->number = number;
	rd_read_ascii(raw, 16, out->name, sizeof(out->name));
	for (int i = 0; i < RD_ZONE_MEMBERS && out->nchannels < CPS_MAX_ZONE_CHANNELS;
	     i++) {
		uint16_t m = rd_u16_le(raw + 0x10 + i * 2);
		if (!m)
			continue;
		out->channels[out->nchannels++] = (int)m;
	}
}

int rd_cp_list_zones(const struct rd_image *img, struct cps_zone *out, size_t cap)
{
	const uint8_t *bank;
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	bank = rd_image_ptr(img, RD_ADDR_ZONE_BANK, RD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	for (unsigned i = 0; i < RD_NUM_ZONES && (size_t)n < cap; i++) {
		const uint8_t *raw = zone_raw_c(bank, i);
		if (!zone_enabled(bank, i) || !zone_valid(raw))
			continue;
		zone_collect(raw, (int)i + 1, &out[n++]);
	}
	return n;
}

int rd_cp_get_zone(const struct rd_image *img, int number, struct cps_zone *out)
{
	const uint8_t *bank, *raw;

	if (!img || !out || number < 1 || number > RD_NUM_ZONES)
		return -1;
	bank = rd_image_ptr(img, RD_ADDR_ZONE_BANK, RD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	raw = zone_raw_c(bank, (unsigned)(number - 1));
	if (!zone_enabled(bank, (unsigned)(number - 1)) || !zone_valid(raw))
		return -1;
	zone_collect(raw, number, out);
	return 0;
}

int rd_cp_put_zone(struct rd_image *img, const struct cps_zone *in)
{
	uint8_t *bank, *raw;
	int m;

	if (!img || !in || in->number < 1 || in->number > RD_NUM_ZONES)
		return -1;
	if (rd_image_alloc(img) != 0)
		return -1;
	bank = rd_image_ptr_mut(img, RD_ADDR_ZONE_BANK, RD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	raw = zone_raw(bank, (unsigned)(in->number - 1));
	memset(raw, 0, RD_ZONE_SIZE);
	rd_write_ascii(raw, 16, in->name);
	m = 0;
	for (int i = 0; i < in->nchannels && m < RD_ZONE_MEMBERS; i++) {
		if (in->channels[i] < 1)
			continue;
		rd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)in->channels[i]);
		m++;
	}
	zone_enable(bank, (unsigned)(in->number - 1), 1);
	return 0;
}

static int scan_enabled(const uint8_t *bank, unsigned idx)
{
	return bank[RD_SCAN_BYMAP_OFF + idx] != 0;
}

static void scan_enable(uint8_t *bank, unsigned idx, int on)
{
	bank[RD_SCAN_BYMAP_OFF + idx] = on ? 0x01 : 0x00;
}

static const uint8_t *scan_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + RD_SCAN_DATA_OFF + idx * RD_SCAN_SIZE;
}

static uint8_t *scan_raw(uint8_t *bank, unsigned idx)
{
	return bank + RD_SCAN_DATA_OFF + idx * RD_SCAN_SIZE;
}

static int scan_valid(const uint8_t *raw)
{
	char name[32];

	/* Name is 15 bytes; byte 0x0f holds flags. */
	rd_read_ascii(raw, 15, name, sizeof(name));
	return name[0] != '\0';
}

int rd_cp_list_scan_lists(const struct rd_image *img, struct cps_scan_list *out,
			  size_t cap)
{
	const uint8_t *bank;
	int n = 0;
	int nscan;

	if (!img || !img->have || !out)
		return -1;
	nscan = rd_num_scan(img);
	bank = rd_image_ptr(img, rd_addr_scan(img), rd_scan_bank_size(img));
	if (!bank)
		return -1;
	for (int i = 0; i < nscan && (size_t)n < cap; i++) {
		const uint8_t *raw = scan_raw_c(bank, (unsigned)i);
		if (!scan_enabled(bank, (unsigned)i) || !scan_valid(raw))
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		rd_read_ascii(raw, 15, out[n].name, sizeof(out[n].name));
		/*
		 * Stored value = 1-based channel + 1 (qdmr setMember).
		 * Value 1 means "selected channel" — skip for cps membership.
		 */
		for (int m = 0; m < RD_SCAN_MEMBERS &&
				out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t v = rd_u16_le(raw + 0x10 + m * 2);
			if (!v)
				break;
			if (v == 1)
				continue; /* selected channel */
			out[n].members[out[n].nmembers++] = (int)v - 1;
		}
		n++;
	}
	return n;
}

int rd_cp_put_scan_list(struct rd_image *img, const struct cps_scan_list *in)
{
	uint8_t *bank, *raw;
	int nscan;
	int existed;
	int m;

	if (!img || !in)
		return -1;
	nscan = rd_num_scan(img);
	if (in->number < 1 || in->number > nscan)
		return -1;
	if (rd_image_alloc(img) != 0)
		return -1;
	bank = rd_image_ptr_mut(img, rd_addr_scan(img), rd_scan_bank_size(img));
	if (!bank)
		return -1;
	raw = scan_raw(bank, (unsigned)(in->number - 1));
	existed = scan_enabled(bank, (unsigned)(in->number - 1)) && scan_valid(raw);
	if (!existed) {
		memset(raw, 0, RD_SCAN_SIZE);
		rd_write_ascii(raw, 15, "");
		raw[0x0f] = 0xff;
		memset(raw + 0x10, 0, RD_SCAN_MEMBERS * 2);
		rd_put_u16_le(raw + 0x50, 0); /* primary clear */
		rd_put_u16_le(raw + 0x52, 0);
		rd_put_u16_le(raw + 0x54, 0);
		raw[0x56] = 1000 / 25; /* hold */
		raw[0x57] = 2000 / 250; /* priority sample */
	}
	rd_write_ascii(raw, 15, in->name);
	memset(raw + 0x10, 0, RD_SCAN_MEMBERS * 2);
	m = 0;
	for (int i = 0; i < in->nmembers && m < RD_SCAN_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		/* store = 1-based channel + 1 */
		rd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)(in->members[i] + 1));
		m++;
	}
	scan_enable(bank, (unsigned)(in->number - 1), 1);
	return 0;
}

static int rxg_enabled(const uint8_t *bank, unsigned idx)
{
	return bank[RD_RXG_COUNT_OFF + idx] != 0;
}

static unsigned rxg_contact_count(const uint8_t *bank, unsigned idx)
{
	uint8_t v = bank[RD_RXG_COUNT_OFF + idx];
	return v ? (unsigned)(v - 1) : 0;
}

static void rxg_set_count(uint8_t *bank, unsigned idx, unsigned n)
{
	bank[RD_RXG_COUNT_OFF + idx] = (uint8_t)(n + 1);
}

static const uint8_t *rxg_raw_c(const struct rd_image *img, const uint8_t *bank,
				unsigned idx)
{
	return bank + RD_RXG_DATA_OFF + idx * rd_rxg_size(img);
}

static uint8_t *rxg_raw(const struct rd_image *img, uint8_t *bank, unsigned idx)
{
	return bank + RD_RXG_DATA_OFF + idx * rd_rxg_size(img);
}

int rd_cp_list_rx_groups(const struct rd_image *img, struct cps_rx_group *out,
			 size_t cap)
{
	const uint8_t *bank;
	int n = 0;
	int max_m;

	if (!img || !img->have || !out)
		return -1;
	bank = rd_image_ptr(img, RD_ADDR_RXG_BANK, rd_rxg_bank_size(img));
	if (!bank)
		return -1;
	max_m = rd_rxg_members(img);
	for (unsigned i = 0; i < RD_NUM_RX_GROUPS && (size_t)n < cap; i++) {
		const uint8_t *raw;
		unsigned cnt;
		char name[32];

		if (!rxg_enabled(bank, i))
			continue;
		raw = rxg_raw_c(img, bank, i);
		rd_read_ascii(raw, 16, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		cnt = rxg_contact_count(bank, i);
		if (cnt > (unsigned)max_m)
			cnt = (unsigned)max_m;
		for (unsigned m = 0; m < cnt && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint16_t v = rd_u16_le(raw + 0x10 + m * 2);
			if (!v)
				break;
			out[n].members[out[n].nmembers++] = (int)v;
		}
		n++;
	}
	return n;
}

int rd_cp_put_rx_group(struct rd_image *img, const struct cps_rx_group *in)
{
	uint8_t *bank, *raw;
	int max_m;
	int m;

	if (!img || !in || in->number < 1 || in->number > RD_NUM_RX_GROUPS)
		return -1;
	if (rd_image_alloc(img) != 0)
		return -1;
	bank = rd_image_ptr_mut(img, RD_ADDR_RXG_BANK, rd_rxg_bank_size(img));
	if (!bank)
		return -1;
	max_m = rd_rxg_members(img);
	raw = rxg_raw(img, bank, (unsigned)(in->number - 1));
	memset(raw, 0, rd_rxg_size(img));
	rd_write_ascii(raw, 16, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < max_m; i++) {
		if (in->members[i] < 1)
			continue;
		rd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	rxg_set_count(bank, (unsigned)(in->number - 1), (unsigned)m);
	return 0;
}
