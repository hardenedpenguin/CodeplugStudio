#include "codeplug.h"
#include "util.h"

#include <stdio.h>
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

/* ---------- contacts / zones / scan / RX groups (qdmr OpenGD77 layouts) ---------- */

static enum ogd_mem ogd_low_mem(const struct ogd_image *img)
{
	/* seg0/seg1: EEPROM on GD77, FLASH on UV380 */
	return img->layout == OGD_LAYOUT_UV380 ? OGD_MEM_FLASH : OGD_MEM_EEPROM;
}

static enum ogd_mem ogd_flash_mem(void)
{
	return OGD_MEM_FLASH;
}

static uint32_t ogd_addr_contacts(const struct ogd_image *img)
{
	return img->layout == OGD_LAYOUT_UV380 ? OGD_ADDR_CONTACTS_UV380
					       : OGD_ADDR_CONTACTS_GD77;
}

static uint32_t ogd_addr_rxg(const struct ogd_image *img)
{
	return img->layout == OGD_LAYOUT_UV380 ? OGD_ADDR_RXG_UV380
					       : OGD_ADDR_RXG_GD77;
}

static int contact_valid(const uint8_t *raw)
{
	char name[32];

	ogd_read_ascii(raw, 16, name, sizeof(name));
	return name[0] != '\0';
}

static void contact_from_raw(const uint8_t *raw, int number, struct cps_contact *out)
{
	uint8_t t;

	memset(out, 0, sizeof(*out));
	out->number = number;
	ogd_read_ascii(raw, 16, out->name, sizeof(out->name));
	out->id = ogd_bcd8_be_get(raw + 0x10);
	t = raw[0x14];
	if (t == 0)
		out->type = 1; /* group */
	else if (t == 2)
		out->type = 2; /* all */
	else
		out->type = 0; /* private */
}

int ogd_cp_list_contacts(const struct ogd_image *img, struct cps_contact *out,
			 size_t cap)
{
	int n = 0;
	uint32_t base;

	if (!img || !img->have || !out)
		return -1;
	base = ogd_addr_contacts(img);
	for (int i = 0; i < OGD_NUM_CONTACTS && (size_t)n < cap; i++) {
		const uint8_t *raw = ogd_image_ptr(
			img, ogd_flash_mem(),
			base + (uint32_t)i * OGD_CONTACT_SIZE, OGD_CONTACT_SIZE);
		if (!raw || !contact_valid(raw))
			continue;
		contact_from_raw(raw, i + 1, &out[n++]);
	}
	return n;
}

int ogd_cp_put_contact(struct ogd_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	uint8_t ts_override = 0x01; /* TimeSlotOverride::None */

	if (!img || !in || in->number < 1 || in->number > OGD_NUM_CONTACTS)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	raw = ogd_image_ptr_mut(img, ogd_flash_mem(),
				ogd_addr_contacts(img) +
					(uint32_t)(in->number - 1) * OGD_CONTACT_SIZE,
				OGD_CONTACT_SIZE);
	if (!raw)
		return -1;

	if (contact_valid(raw)) {
		struct cps_contact existing;

		contact_from_raw(raw, in->number, &existing);
		if (existing.id == in->id && existing.type == in->type &&
		    strcmp(existing.name, in->name) == 0)
			return 0;
		ts_override = raw[0x17]; /* preserve TS override */
	}

	memset(raw, 0, OGD_CONTACT_SIZE);
	ogd_write_ascii(raw, 16, in->name);
	ogd_bcd8_be_set(raw + 0x10, in->id);
	if (in->type == 1)
		raw[0x14] = 0;
	else if (in->type == 2)
		raw[0x14] = 2;
	else
		raw[0x14] = 1;
	raw[0x17] = ts_override;
	return 0;
}

static int zone_enabled(const uint8_t *bank, unsigned idx)
{
	return ogd_bit_get(bank, OGD_ZONE_BITMAP_OFF + idx / 8u, idx % 8u);
}

static void zone_enable(uint8_t *bank, unsigned idx, int on)
{
	ogd_bit_set(bank, OGD_ZONE_BITMAP_OFF + idx / 8u, idx % 8u, on);
}

static const uint8_t *zone_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + OGD_ZONE_DATA_OFF + idx * OGD_ZONE_SIZE;
}

static uint8_t *zone_raw(uint8_t *bank, unsigned idx)
{
	return bank + OGD_ZONE_DATA_OFF + idx * OGD_ZONE_SIZE;
}

static int zone_valid(const uint8_t *raw)
{
	char name[32];

	ogd_read_ascii(raw, 16, name, sizeof(name));
	return name[0] != '\0';
}

static void zone_collect(const uint8_t *raw, int number, struct cps_zone *out)
{
	memset(out, 0, sizeof(*out));
	out->number = number;
	ogd_read_ascii(raw, 16, out->name, sizeof(out->name));
	/*
	 * On disk: stored = 1-based channel number (qdmr stores 0-based idx+1).
	 */
	for (int i = 0; i < OGD_ZONE_MEMBERS && out->nchannels < CPS_MAX_ZONE_CHANNELS;
	     i++) {
		uint16_t v = ogd_u16_le(raw + 0x10 + i * 2);
		if (!v)
			continue;
		out->channels[out->nchannels++] = (int)v;
	}
}

int ogd_cp_list_zones(const struct ogd_image *img, struct cps_zone *out, size_t cap)
{
	const uint8_t *bank;
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	bank = ogd_image_ptr(img, ogd_low_mem(img), OGD_ADDR_ZONE_BANK,
			     OGD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	for (unsigned i = 0; i < OGD_NUM_ZONES && (size_t)n < cap; i++) {
		const uint8_t *raw = zone_raw_c(bank, i);
		if (!zone_enabled(bank, i) || !zone_valid(raw))
			continue;
		zone_collect(raw, (int)i + 1, &out[n++]);
	}
	return n;
}

int ogd_cp_get_zone(const struct ogd_image *img, int number, struct cps_zone *out)
{
	const uint8_t *bank, *raw;

	if (!img || !out || number < 1 || number > OGD_NUM_ZONES)
		return -1;
	bank = ogd_image_ptr(img, ogd_low_mem(img), OGD_ADDR_ZONE_BANK,
			     OGD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	raw = zone_raw_c(bank, (unsigned)(number - 1));
	if (!zone_enabled(bank, (unsigned)(number - 1)) || !zone_valid(raw))
		return -1;
	zone_collect(raw, number, out);
	return 0;
}

int ogd_cp_put_zone(struct ogd_image *img, const struct cps_zone *in)
{
	uint8_t *bank, *raw;
	int m;

	if (!img || !in || in->number < 1 || in->number > OGD_NUM_ZONES)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	bank = ogd_image_ptr_mut(img, ogd_low_mem(img), OGD_ADDR_ZONE_BANK,
				 OGD_ZONE_BANK_SIZE);
	if (!bank)
		return -1;
	raw = zone_raw(bank, (unsigned)(in->number - 1));
	memset(raw, 0, OGD_ZONE_SIZE);
	ogd_write_ascii(raw, 16, in->name);
	m = 0;
	for (int i = 0; i < in->nchannels && m < OGD_ZONE_MEMBERS; i++) {
		if (in->channels[i] < 1)
			continue;
		ogd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)in->channels[i]);
		m++;
	}
	zone_enable(bank, (unsigned)(in->number - 1), 1);
	return 0;
}

static int scan_enabled(const uint8_t *bank, unsigned idx)
{
	return bank[OGD_SCAN_BYMAP_OFF + idx] != 0;
}

static void scan_enable(uint8_t *bank, unsigned idx, int on)
{
	bank[OGD_SCAN_BYMAP_OFF + idx] = on ? 0x01 : 0x00;
}

static const uint8_t *scan_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + OGD_SCAN_DATA_OFF + idx * OGD_SCAN_SIZE;
}

static uint8_t *scan_raw(uint8_t *bank, unsigned idx)
{
	return bank + OGD_SCAN_DATA_OFF + idx * OGD_SCAN_SIZE;
}

static int scan_valid(const uint8_t *raw)
{
	char name[32];

	ogd_read_ascii(raw, 15, name, sizeof(name));
	return name[0] != '\0';
}

int ogd_cp_list_scan_lists(const struct ogd_image *img, struct cps_scan_list *out,
			   size_t cap)
{
	const uint8_t *bank;
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	bank = ogd_image_ptr(img, ogd_low_mem(img), OGD_ADDR_SCAN, OGD_SCAN_BANK_SIZE);
	if (!bank)
		return -1;
	for (int i = 0; i < OGD_NUM_SCAN && (size_t)n < cap; i++) {
		const uint8_t *raw = scan_raw_c(bank, (unsigned)i);
		if (!scan_enabled(bank, (unsigned)i) || !scan_valid(raw))
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		ogd_read_ascii(raw, 15, out[n].name, sizeof(out[n].name));
		for (int m = 0; m < OGD_SCAN_MEMBERS &&
				out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t v = ogd_u16_le(raw + 0x10 + m * 2);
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

int ogd_cp_put_scan_list(struct ogd_image *img, const struct cps_scan_list *in)
{
	uint8_t *bank, *raw;
	int existed;
	int m;

	if (!img || !in || in->number < 1 || in->number > OGD_NUM_SCAN)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	bank = ogd_image_ptr_mut(img, ogd_low_mem(img), OGD_ADDR_SCAN,
				 OGD_SCAN_BANK_SIZE);
	if (!bank)
		return -1;
	raw = scan_raw(bank, (unsigned)(in->number - 1));
	existed = scan_enabled(bank, (unsigned)(in->number - 1)) && scan_valid(raw);
	if (!existed) {
		memset(raw, 0, OGD_SCAN_SIZE);
		raw[0x0f] = 0xff;
		ogd_put_u16_le(raw + 0x50, 0);
		ogd_put_u16_le(raw + 0x52, 0);
		ogd_put_u16_le(raw + 0x54, 0);
		raw[0x56] = 1000 / 25;
		raw[0x57] = 2000 / 250;
	}
	ogd_write_ascii(raw, 15, in->name);
	memset(raw + 0x10, 0, OGD_SCAN_MEMBERS * 2);
	m = 0;
	for (int i = 0; i < in->nmembers && m < OGD_SCAN_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		ogd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)(in->members[i] + 1));
		m++;
	}
	scan_enable(bank, (unsigned)(in->number - 1), 1);
	return 0;
}

static int rxg_enabled(const uint8_t *bank, unsigned idx)
{
	return bank[OGD_RXG_COUNT_OFF + idx] != 0;
}

static unsigned rxg_contact_count(const uint8_t *bank, unsigned idx)
{
	uint8_t v = bank[OGD_RXG_COUNT_OFF + idx];
	return v ? (unsigned)(v - 1) : 0;
}

static void rxg_set_count(uint8_t *bank, unsigned idx, unsigned n)
{
	bank[OGD_RXG_COUNT_OFF + idx] = (uint8_t)(n + 1);
}

static const uint8_t *rxg_raw_c(const uint8_t *bank, unsigned idx)
{
	return bank + OGD_RXG_DATA_OFF + idx * OGD_RXG_SIZE;
}

static uint8_t *rxg_raw(uint8_t *bank, unsigned idx)
{
	return bank + OGD_RXG_DATA_OFF + idx * OGD_RXG_SIZE;
}

int ogd_cp_list_rx_groups(const struct ogd_image *img, struct cps_rx_group *out,
			  size_t cap)
{
	const uint8_t *bank;
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	bank = ogd_image_ptr(img, ogd_flash_mem(), ogd_addr_rxg(img),
			     OGD_RXG_BANK_SIZE);
	if (!bank)
		return -1;
	for (unsigned i = 0; i < OGD_NUM_RX_GROUPS && (size_t)n < cap; i++) {
		const uint8_t *raw;
		unsigned cnt;
		char name[32];

		if (!rxg_enabled(bank, i))
			continue;
		raw = rxg_raw_c(bank, i);
		ogd_read_ascii(raw, 15, name, sizeof(name));
		if (!name[0])
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		snprintf(out[n].name, sizeof(out[n].name), "%s", name);
		cnt = rxg_contact_count(bank, i);
		if (cnt > OGD_RXG_MEMBERS)
			cnt = OGD_RXG_MEMBERS;
		for (unsigned m = 0; m < cnt && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint16_t v = ogd_u16_le(raw + 0x10 + m * 2);
			if (!v)
				break;
			/* stored = 0-based contact idx + 1 → 1-based contact number */
			out[n].members[out[n].nmembers++] = (int)v;
		}
		n++;
	}
	return n;
}

int ogd_cp_put_rx_group(struct ogd_image *img, const struct cps_rx_group *in)
{
	uint8_t *bank, *raw;
	int m;

	if (!img || !in || in->number < 1 || in->number > OGD_NUM_RX_GROUPS)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	bank = ogd_image_ptr_mut(img, ogd_flash_mem(), ogd_addr_rxg(img),
				 OGD_RXG_BANK_SIZE);
	if (!bank)
		return -1;
	raw = rxg_raw(bank, (unsigned)(in->number - 1));
	memset(raw, 0, OGD_RXG_SIZE);
	ogd_write_ascii(raw, 15, in->name);
	m = 0;
	for (int i = 0; i < in->nmembers && m < OGD_RXG_MEMBERS; i++) {
		if (in->members[i] < 1)
			continue;
		ogd_put_u16_le(raw + 0x10 + m * 2, (uint16_t)in->members[i]);
		m++;
	}
	rxg_set_count(bank, (unsigned)(in->number - 1), (unsigned)m);
	return 0;
}

#define OGD_ADDR_GENERAL 0x00E0u
#define OGD_GENERAL_SIZE 0x28u

int ogd_cp_list_radio_ids(const struct ogd_image *img, struct cps_radio_id *out,
			  size_t cap)
{
	const uint8_t *gs;

	if (!img || !out || cap < 1)
		return -1;
	if (!img->have)
		return 0;
	/* Prefer layout-correct memory; fall back so GD77/UV380 both work. */
	if (img->layout == OGD_LAYOUT_GD77) {
		gs = ogd_image_ptr(img, OGD_MEM_EEPROM, OGD_ADDR_GENERAL,
				   OGD_GENERAL_SIZE);
		if (!gs)
			gs = ogd_image_ptr(img, OGD_MEM_FLASH, OGD_ADDR_GENERAL,
					   OGD_GENERAL_SIZE);
	} else {
		gs = ogd_image_ptr(img, OGD_MEM_FLASH, OGD_ADDR_GENERAL,
				   OGD_GENERAL_SIZE);
		if (!gs)
			gs = ogd_image_ptr(img, OGD_MEM_EEPROM, OGD_ADDR_GENERAL,
					   OGD_GENERAL_SIZE);
	}
	if (!gs)
		return 0;
	memset(&out[0], 0, sizeof(out[0]));
	out[0].number = 1;
	ogd_read_ascii(gs, 8, out[0].name, sizeof(out[0].name));
	out[0].id = ogd_bcd8_be_get(gs + 8);
	return out[0].id != 0 || out[0].name[0] ? 1 : 0;
}

int ogd_cp_put_radio_id(struct ogd_image *img, const struct cps_radio_id *in)
{
	uint8_t *gs;
	enum ogd_mem mem = OGD_MEM_FLASH;

	if (!img || !in || in->number != 1)
		return -1;
	if (ogd_image_alloc(img) != 0)
		return -1;
	if (img->layout == OGD_LAYOUT_GD77)
		mem = OGD_MEM_EEPROM;
	gs = ogd_image_ptr_mut(img, mem, OGD_ADDR_GENERAL, OGD_GENERAL_SIZE);
	if (!gs)
		return -1;
	ogd_write_ascii(gs, 8, in->name);
	ogd_bcd8_be_set(gs + 8, in->id);
	return 0;
}
