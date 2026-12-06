#include "codeplug.h"
#include "settings.h"
#include "util.h"

#include <string.h>

static int ch_valid(const uint8_t *raw)
{
	uint16_t c0 = tyt_u16_le(raw + 0x20);
	return c0 != 0 && c0 != 0xffff;
}

static void ch_from_raw(const uint8_t *raw, int number, struct cps_channel *out)
{
	uint8_t b0 = raw[0], b1 = raw[1], b4 = raw[4];
	int mode = tyt_get_bits(b0, 0, 2);
	int bw = tyt_get_bits(b0, 2, 2);
	int ts = tyt_get_bits(b1, 2, 2);
	int pwr = tyt_get_bits(b4, 2, 2); /* UV390 power field */

	memset(out, 0, sizeof(*out));
	out->number = number;
	tyt_read_name(raw + 0x20, 16, out->name, sizeof(out->name));
	out->rx_hz = tyt_bcd8_le_get(raw + 0x10) * 10u;
	out->tx_hz = tyt_bcd8_le_get(raw + 0x14) * 10u;
	out->rx_tone = tyt_decode_tone(tyt_u16_le(raw + 0x18));
	out->tx_tone = tyt_decode_tone(tyt_u16_le(raw + 0x1a));
	out->modulation = (mode == 2) ? 1 : 0; /* 0 FM, 1 DMR for UI */
	out->bandwidth = (bw == 0) ? 1 : 0; /* nicFW-ish: 0 wide 1 narrow */
	out->tx_power = (uint8_t)pwr;
	out->rx_only = tyt_get_bits(b1, 1, 1);
	out->color_code = tyt_get_bits(b1, 4, 4);
	out->timeslot = (ts == 2) ? 2 : 1;
	{
		uint16_t ci = tyt_u16_le(raw + 0x06);
		out->contact = ci > 0 ? (int)ci : 0;
	}
	out->scan_list = raw[0x0b];
	out->rx_group = raw[0x0c];
	out->empty = 0;
}

static void ch_to_raw(uint8_t *raw, const struct cps_channel *in)
{
	memset(raw, 0xff, TYT_CHANNEL_SIZE);
	memset(raw + 0x20, 0x00, 32);
	raw[0] = 0;
	raw[1] = 0;
	raw[2] = 0;
	raw[3] = 0;
	raw[4] = 0xc3; /* unknown default from docs */
	tyt_set_bits(&raw[0], 0, 2, in->modulation ? 2 : 1);
	tyt_set_bits(&raw[0], 2, 2, in->bandwidth ? 0 : 2); /* narrow=12.5 / wide=25 */
	tyt_set_bits(&raw[0], 5, 1, 1); /* squelch normal */
	tyt_set_bits(&raw[1], 1, 1, in->rx_only ? 1 : 0);
	tyt_set_bits(&raw[1], 0, 1, 1); /* talkaround inverted off */
	tyt_set_bits(&raw[1], 2, 2, in->timeslot == 2 ? 2 : 1);
	tyt_set_bits(&raw[1], 4, 4, in->color_code & 0x0f);
	tyt_set_bits(&raw[4], 2, 2, in->tx_power > 2 ? 2 : in->tx_power);
	tyt_put_u16_le(raw + 0x06, in->contact > 0 ? (uint16_t)in->contact : 0);
	raw[0x0b] = (uint8_t)(in->scan_list & 0xff);
	raw[0x0c] = (uint8_t)(in->rx_group & 0xff);
	tyt_bcd8_le_set(raw + 0x10, in->rx_hz / 10u);
	tyt_bcd8_le_set(raw + 0x14, in->tx_hz / 10u);
	tyt_put_u16_le(raw + 0x18, tyt_encode_tone(in->rx_tone));
	tyt_put_u16_le(raw + 0x1a, tyt_encode_tone(in->tx_tone));
	raw[0x1e] = 0xff;
	raw[0x1f] = 0xfc; /* GPS inverted defaults */
	tyt_write_name(raw + 0x20, 16, in->name);
}

/*
 * Compare decoded channel fields only.
 * Unmodeled image bytes are intentionally ignored.
 */
static int ch_fields_equal(const struct cps_channel *a, const struct cps_channel *b)
{
	return a->number == b->number
		&& strcmp(a->name, b->name) == 0
		&& a->rx_hz == b->rx_hz
		&& a->tx_hz == b->tx_hz
		&& a->rx_tone == b->rx_tone
		&& a->tx_tone == b->tx_tone
		&& a->modulation == b->modulation
		&& a->bandwidth == b->bandwidth
		&& a->tx_power == b->tx_power
		&& a->rx_only == b->rx_only
		&& a->color_code == b->color_code
		&& a->timeslot == b->timeslot
		&& a->contact == b->contact
		&& a->scan_list == b->scan_list
		&& a->rx_group == b->rx_group;
}

int tyt_cp_list_channels(const struct tyt_image *img, struct cps_channel *out, size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	int nch = tyt_num_channels(img);
	for (int i = 0; i < nch && (size_t)n < cap; i++) {
		const uint8_t *raw =
			tyt_image_ptr(img, tyt_addr_channels(img) + (uint32_t)i * TYT_CHANNEL_SIZE,
				      TYT_CHANNEL_SIZE);
		if (!raw || !ch_valid(raw))
			continue;
		ch_from_raw(raw, i + 1, &out[n++]);
	}
	return n;
}

int tyt_cp_get_channel(const struct tyt_image *img, int number, struct cps_channel *out)
{
	const uint8_t *raw;

	if (!img || !out || number < 1 || number > tyt_num_channels(img))
		return -1;
	raw = tyt_image_ptr(img, tyt_addr_channels(img) + (uint32_t)(number - 1) * TYT_CHANNEL_SIZE,
			    TYT_CHANNEL_SIZE);
	if (!raw || !ch_valid(raw))
		return -1;
	ch_from_raw(raw, number, out);
	return 0;
}

int tyt_cp_put_channel(struct tyt_image *img, const struct cps_channel *in)
{
	uint8_t *raw;

	if (!img || !in || in->number < 1 || in->number > tyt_num_channels(img))
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	raw = tyt_image_ptr_mut(img,
				tyt_addr_channels(img) + (uint32_t)(in->number - 1) * TYT_CHANNEL_SIZE,
				TYT_CHANNEL_SIZE);
	if (!raw)
		return -1;
	/*
	 * Preserve the complete original record when none of its
	 * decoded fields has changed (unmodeled bytes survive).
	 */
	if (ch_valid(raw)) {
		struct cps_channel existing;

		ch_from_raw(raw, in->number, &existing);
		if (ch_fields_equal(&existing, in))
			return 0;
	}
	ch_to_raw(raw, in);
	return 0;
}

static int contact_valid(const uint8_t *raw)
{
	uint8_t type = tyt_get_bits(raw[3], 0, 2);
	uint16_t n0 = tyt_u16_le(raw + 4);
	return type != 0 && n0 != 0 && n0 != 0xffff;
}

int tyt_cp_list_contacts(const struct tyt_image *img, struct cps_contact *out, size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	int nct = tyt_num_contacts(img);
	for (int i = 0; i < nct && (size_t)n < cap; i++) {
		const uint8_t *raw =
			tyt_image_ptr(img, tyt_addr_contacts(img) + (uint32_t)i * TYT_CONTACT_SIZE,
				      TYT_CONTACT_SIZE);
		uint8_t ctype;
		if (!raw || !contact_valid(raw))
			continue;
		ctype = tyt_get_bits(raw[3], 0, 2);
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		out[n].id = tyt_u24_le(raw);
		/* radio: 1=group 2=private 3=all → cps: 0=private 1=group 2=all */
		if (ctype == 1)
			out[n].type = 1;
		else if (ctype == 3)
			out[n].type = 2;
		else
			out[n].type = 0;
		tyt_read_name(raw + 4, 16, out[n].name, sizeof(out[n].name));
		n++;
	}
	return n;
}

int tyt_cp_put_contact(struct tyt_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	uint8_t ctype;

	if (!img || !in || in->number < 1 || in->number > tyt_num_contacts(img))
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	raw = tyt_image_ptr_mut(img,
				tyt_addr_contacts(img) + (uint32_t)(in->number - 1) * TYT_CONTACT_SIZE,
				TYT_CONTACT_SIZE);
	if (!raw)
		return -1;

	/* Preserve unmodeled contact bytes when decoded fields are unchanged. */
	if (contact_valid(raw)) {
		struct cps_contact existing;
		uint8_t existing_type = tyt_get_bits(raw[3], 0, 2);

		memset(&existing, 0, sizeof(existing));
		existing.number = in->number;
		existing.id = tyt_u24_le(raw);
		if (existing_type == 1)
			existing.type = 1;
		else if (existing_type == 3)
			existing.type = 2;
		else
			existing.type = 0;
		tyt_read_name(raw + 4, 16, existing.name, sizeof(existing.name));
		if (existing.number == in->number
		    && existing.id == in->id
		    && existing.type == in->type
		    && strcmp(existing.name, in->name) == 0)
			return 0;
	}

	memset(raw, 0, TYT_CONTACT_SIZE);
	tyt_put_u24_le(raw, in->id);
	if (in->type == 1)
		ctype = 1;
	else if (in->type == 2)
		ctype = 3;
	else
		ctype = 2;
	raw[3] = 0xc0; /* unknown bits */
	tyt_set_bits(&raw[3], 0, 2, ctype);
	tyt_write_name(raw + 4, 16, in->name);
	return 0;
}

static int zone_valid(const uint8_t *z)
{
	uint16_t c0 = tyt_u16_le(z);
	return c0 != 0 && c0 != 0xffff;
}

static void zone_collect(const struct tyt_image *img, int index, struct cps_zone *out)
{
	const uint8_t *z = tyt_image_ptr(img, TYT_ADDR_ZONES + (uint32_t)index * TYT_ZONE_SIZE,
					 TYT_ZONE_SIZE);
	const uint8_t *ext = NULL;

	memset(out, 0, sizeof(*out));
	out->number = index + 1;
	if (!z)
		return;
	tyt_read_name(z, 16, out->name, sizeof(out->name));

	if (tyt_has_zoneext(img))
		ext = tyt_image_ptr(img, TYT_ADDR_ZONEEXTS + (uint32_t)index * TYT_ZONEEXT_SIZE,
				    TYT_ZONEEXT_SIZE);

	/*
	 * UV380 layout (qdmr ZoneElement + ZoneExtElement):
	 *   base @0x20: Channel A members 0..15
	 *   ext  @0x00: Channel A members 16..63 (48 slots)
	 *   ext  @0x60: Channel B members 0..63 (64 slots)
	 * MD-380 / no ext: base 16 members only (treated as A).
	 */
	if (ext) {
		for (int i = 0; i < 16 && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
			uint16_t m = tyt_u16_le(z + 0x20 + i * 2);
			if (m)
				out->channels[out->nchannels++] = (int)m;
		}
		for (int i = 0; i < 48 && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
			uint16_t m = tyt_u16_le(ext + i * 2);
			if (m)
				out->channels[out->nchannels++] = (int)m;
		}
		for (int i = 0; i < 64 && out->nchannels_b < CPS_MAX_ZONE_CHANNELS; i++) {
			uint16_t m = tyt_u16_le(ext + 0x60 + i * 2);
			if (m)
				out->channels_b[out->nchannels_b++] = (int)m;
		}
	} else {
		for (int i = 0; i < 16 && out->nchannels < CPS_MAX_ZONE_CHANNELS; i++) {
			uint16_t m = tyt_u16_le(z + 0x20 + i * 2);
			if (m)
				out->channels[out->nchannels++] = (int)m;
		}
	}
}

int tyt_cp_list_zones(const struct tyt_image *img, struct cps_zone *out, size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	for (int i = 0; i < TYT_NUM_ZONES && (size_t)n < cap; i++) {
		const uint8_t *z =
			tyt_image_ptr(img, TYT_ADDR_ZONES + (uint32_t)i * TYT_ZONE_SIZE,
				      TYT_ZONE_SIZE);
		if (!z || !zone_valid(z))
			continue;
		zone_collect(img, i, &out[n++]);
	}
	return n;
}

int tyt_cp_get_zone(const struct tyt_image *img, int number, struct cps_zone *out)
{
	const uint8_t *z;

	if (!img || !out || number < 1 || number > TYT_NUM_ZONES)
		return -1;
	z = tyt_image_ptr(img, TYT_ADDR_ZONES + (uint32_t)(number - 1) * TYT_ZONE_SIZE,
			  TYT_ZONE_SIZE);
	if (!z || !zone_valid(z))
		return -1;
	zone_collect(img, number - 1, out);
	return 0;
}

int tyt_cp_put_zone(struct tyt_image *img, const struct cps_zone *in)
{
	uint8_t *z, *ext = NULL;
	int i, na = 0, nb = 0;

	if (!img || !in || in->number < 1 || in->number > TYT_NUM_ZONES)
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	z = tyt_image_ptr_mut(img, TYT_ADDR_ZONES + (uint32_t)(in->number - 1) * TYT_ZONE_SIZE,
			      TYT_ZONE_SIZE);
	if (!z)
		return -1;
	if (tyt_has_zoneext(img)) {
		ext = tyt_image_ptr_mut(
			img, TYT_ADDR_ZONEEXTS + (uint32_t)(in->number - 1) * TYT_ZONEEXT_SIZE,
			TYT_ZONEEXT_SIZE);
		if (!ext)
			return -1;
		memset(ext, 0, TYT_ZONEEXT_SIZE);
	}
	memset(z, 0, TYT_ZONE_SIZE);
	tyt_write_name(z, 16, in->name);

	/* Channel A: first 16 in base zone; remainder in ZoneExt A. */
	na = 0;
	for (i = 0; i < in->nchannels && na < 64; i++) {
		if (in->channels[i] < 1)
			continue;
		if (na < 16)
			tyt_put_u16_le(z + 0x20 + na * 2, (uint16_t)in->channels[i]);
		else if (ext)
			tyt_put_u16_le(ext + (na - 16) * 2, (uint16_t)in->channels[i]);
		else
			break;
		na++;
	}

	/* Channel B: ZoneExt B only (UV380). */
	if (ext) {
		nb = 0;
		for (i = 0; i < in->nchannels_b && nb < 64; i++) {
			if (in->channels_b[i] < 1)
				continue;
			tyt_put_u16_le(ext + 0x60 + nb * 2, (uint16_t)in->channels_b[i]);
			nb++;
		}
	}
	tyt_cp_clamp_boot_channels(img);
	return 0;
}

void tyt_cp_clamp_boot_channels(struct tyt_image *img)
{
	uint8_t *boot;
	struct cps_zone z;
	unsigned zone, ca, cb;

	if (!img || !img->have)
		return;
	boot = tyt_image_ptr_mut(img, TYT_ADDR_BOOT, TYT_BOOT_SIZE);
	if (!boot)
		return;
	zone = boot[0x03];
	ca = boot[0x04];
	cb = boot[0x06];
	if (zone < 1 || zone > TYT_NUM_ZONES)
		return;
	if (tyt_cp_get_zone(img, (int)zone, &z) != 0)
		return;
	if (z.nchannels < 1)
		boot[0x04] = 1;
	else if (ca < 1 || ca > (unsigned)z.nchannels)
		boot[0x04] = 1;
	if (z.nchannels_b < 1)
		boot[0x06] = 1;
	else if (cb < 1 || cb > (unsigned)z.nchannels_b)
		boot[0x06] = 1;
}

static int scan_valid(const uint8_t *raw)
{
	uint16_t c0 = tyt_u16_le(raw);
	return c0 != 0 && c0 != 0xffff;
}

int tyt_cp_list_scan_lists(const struct tyt_image *img, struct cps_scan_list *out, size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	for (int i = 0; i < TYT_NUM_SCANLISTS && (size_t)n < cap; i++) {
		const uint8_t *raw =
			tyt_image_ptr(img, TYT_ADDR_SCANLISTS + (uint32_t)i * TYT_SCANLIST_SIZE,
				      TYT_SCANLIST_SIZE);
		if (!raw || !scan_valid(raw))
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		tyt_read_name(raw, 16, out[n].name, sizeof(out[n].name));
		for (int m = 0; m < TYT_SCAN_MEMBERS && out[n].nmembers < CPS_MAX_SCAN_MEMBERS;
		     m++) {
			uint16_t idx = tyt_u16_le(raw + 0x2a + m * 2);
			if (!idx)
				break;
			out[n].members[out[n].nmembers++] = (int)idx;
		}
		n++;
	}
	return n;
}

int tyt_cp_put_scan_list(struct tyt_image *img, const struct cps_scan_list *in)
{
	uint8_t *raw;
	int m;
	int existed;

	if (!img || !in || in->number < 1 || in->number > TYT_NUM_SCANLISTS)
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	raw = tyt_image_ptr_mut(img,
				TYT_ADDR_SCANLISTS + (uint32_t)(in->number - 1) * TYT_SCANLIST_SIZE,
				TYT_SCANLIST_SIZE);
	if (!raw)
		return -1;

	/*
	 * Initialize newly allocated records only.
	 * Preserve unmodeled settings (priority/hold/…) in existing lists.
	 */
	existed = scan_valid(raw);
	if (!existed) {
		memset(raw, 0, TYT_SCANLIST_SIZE);
		tyt_put_u16_le(raw + 0x20, 0xffff);
		tyt_put_u16_le(raw + 0x22, 0xffff);
		tyt_put_u16_le(raw + 0x24, 0xffff);
		raw[0x26] = 0xf1;
		raw[0x27] = 500 / 25; /* hold time */
		raw[0x28] = 2000 / 250; /* priority sample */
		raw[0x29] = 0xff;
	}

	tyt_write_name(raw, 16, in->name);

	/* Reset only the channel membership field. */
	memset(raw + 0x2a, 0, TYT_SCAN_MEMBERS * 2);
	for (m = 0; m < in->nmembers && m < TYT_SCAN_MEMBERS; m++) {
		if (in->members[m] < 1)
			continue;
		tyt_put_u16_le(raw + 0x2a + m * 2, (uint16_t)in->members[m]);
	}
	return 0;
}

static int rxg_valid(const uint8_t *raw)
{
	uint16_t c0 = tyt_u16_le(raw);
	return c0 != 0 && c0 != 0xffff;
}

int tyt_cp_list_rx_groups(const struct tyt_image *img, struct cps_rx_group *out, size_t cap)
{
	int n = 0;

	if (!img || !img->have || !out)
		return -1;
	for (int i = 0; i < TYT_NUM_RXGROUPS && (size_t)n < cap; i++) {
		const uint8_t *raw =
			tyt_image_ptr(img, TYT_ADDR_RXGROUPS + (uint32_t)i * TYT_RXGROUP_SIZE,
				      TYT_RXGROUP_SIZE);
		if (!raw || !rxg_valid(raw))
			continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = i + 1;
		tyt_read_name(raw, 16, out[n].name, sizeof(out[n].name));
		for (int m = 0; m < TYT_RXG_MEMBERS && out[n].nmembers < CPS_MAX_RXG_MEMBERS;
		     m++) {
			uint16_t idx = tyt_u16_le(raw + 0x20 + m * 2);
			if (!idx)
				break;
			out[n].members[out[n].nmembers++] = (int)idx;
		}
		n++;
	}
	return n;
}

int tyt_cp_put_rx_group(struct tyt_image *img, const struct cps_rx_group *in)
{
	uint8_t *raw;
	int m;

	if (!img || !in || in->number < 1 || in->number > TYT_NUM_RXGROUPS)
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	raw = tyt_image_ptr_mut(img,
				TYT_ADDR_RXGROUPS + (uint32_t)(in->number - 1) * TYT_RXGROUP_SIZE,
				TYT_RXGROUP_SIZE);
	if (!raw)
		return -1;
	memset(raw, 0, TYT_RXGROUP_SIZE);
	tyt_write_name(raw, 16, in->name);
	for (m = 0; m < in->nmembers && m < TYT_RXG_MEMBERS; m++) {
		if (in->members[m] < 1)
			continue;
		tyt_put_u16_le(raw + 0x20 + m * 2, (uint16_t)in->members[m]);
	}
	return 0;
}

int tyt_cp_list_radio_ids(const struct tyt_image *img, struct cps_radio_id *out, size_t cap)
{
	const uint8_t *set;

	if (!img || !img->have || !out || cap < 1)
		return -1;
	set = tyt_image_ptr(img, TYT_ADDR_SETTINGS, TYT_SETTINGS_SIZE);
	if (!set)
		return 0;
	memset(&out[0], 0, sizeof(out[0]));
	out[0].number = 1;
	out[0].id = tyt_u24_le(set + 0x44);
	tyt_read_name(set + 0x70, 16, out[0].name, sizeof(out[0].name));
	if (out[0].id == 0 && !out[0].name[0])
		return 0;
	return 1;
}

int tyt_cp_put_radio_id(struct tyt_image *img, const struct cps_radio_id *in)
{
	uint8_t *set;

	if (!img || !in || in->number != 1)
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	set = tyt_image_ptr_mut(img, TYT_ADDR_SETTINGS, TYT_SETTINGS_SIZE);
	if (!set)
		return -1;
	tyt_put_u24_le(set + 0x44, in->id);
	set[0x47] = 0;
	tyt_write_name(set + 0x70, 16, in->name);
	return 0;
}

int tyt_cp_get_settings(const struct tyt_image *img, struct cps_settings *out)
{
	return tyt_settings_from_image(img, out);
}

int tyt_cp_put_settings(struct tyt_image *img, const struct cps_settings *in)
{
	return tyt_settings_to_image(img, in);
}
