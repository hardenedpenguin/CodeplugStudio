#include "codeplug.h"
#include "image.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ANSI/TIA CTCSS tones in 0.1 Hz — index matches OpenRTX CTCSSfreq. */
static const uint16_t ctcss_tenths[] = {
	670,  693,  719,  744,  770,  797,  825,  854,  885,  915,  948,  974,
	1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462,
	1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862,
	1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418,
	2503, 2541,
};

static uint16_t tone_from_fm_byte(uint8_t v)
{
	int idx = v & 0x7f;
	if (!(v & 0x80) || idx >= (int)(sizeof(ctcss_tenths) / sizeof(ctcss_tenths[0])))
		return 0;
	return ctcss_tenths[idx];
}

static uint8_t fm_byte_from_tone(uint16_t tenths)
{
	if (tenths == 0)
		return 0;
	for (size_t i = 0; i < sizeof(ctcss_tenths) / sizeof(ctcss_tenths[0]); i++) {
		if (ctcss_tenths[i] == tenths)
			return (uint8_t)(0x80 | (unsigned)i);
	}
	return 0;
}

static int hdr_counts(const struct orx_image *img, uint16_t *ct, uint16_t *ch,
		      uint16_t *bk)
{
	if (!orx_image_valid(img))
		return -1;
	*ct = orx_u16_le(img->data + 82);
	*ch = orx_u16_le(img->data + 84);
	*bk = orx_u16_le(img->data + 86);
	return 0;
}

static size_t contacts_off(void)
{
	return ORX_HDR_SIZE;
}

static size_t channels_off(uint16_t ct)
{
	return ORX_HDR_SIZE + (size_t)ct * ORX_CONTACT_SIZE;
}

static size_t bank_offsets_off(uint16_t ct, uint16_t ch)
{
	return channels_off(ct) + (size_t)ch * ORX_CHANNEL_SIZE;
}

static size_t banks_data_off(uint16_t ct, uint16_t ch, uint16_t bk)
{
	return bank_offsets_off(ct, ch) + (size_t)bk * 4;
}

int orx_image_valid(const struct orx_image *img)
{
	uint16_t ct, ch, bk;
	size_t need;

	if (!img || !img->have || !img->data || img->size < ORX_HDR_SIZE)
		return 0;
	if (orx_u64_le(img->data) != ORX_MAGIC)
		return 0;
	ct = orx_u16_le(img->data + 82);
	ch = orx_u16_le(img->data + 84);
	bk = orx_u16_le(img->data + 86);
	need = banks_data_off(ct, ch, bk);
	if (img->size < need)
		return 0;
	return 1;
}

static const uint8_t *channel_ptr(const struct orx_image *img, int index)
{
	uint16_t ct, ch, bk;

	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return NULL;
	if (index < 0 || (uint16_t)index >= ch)
		return NULL;
	return img->data + channels_off(ct) + (size_t)index * ORX_CHANNEL_SIZE;
}

static uint8_t *channel_ptr_mut(struct orx_image *img, int index)
{
	return (uint8_t *)channel_ptr(img, index);
}

/* Grow contact/channel tables (never shrink). Bank offsets stay relative. */
static int orx_ensure_counts(struct orx_image *img, uint16_t ct_new, uint16_t ch_new)
{
	uint16_t ct, ch, bk;
	size_t old_banks_off, banks_bytes, out_sz;
	uint8_t *out;

	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return -1;
	if (ct_new < ct)
		ct_new = ct;
	if (ch_new < ch)
		ch_new = ch;
	if (ct_new == ct && ch_new == ch)
		return 0;
	if (ct_new > 4096 || ch_new > 4096)
		return -1;

	old_banks_off = bank_offsets_off(ct, ch);
	if (img->size < old_banks_off)
		return -1;
	banks_bytes = img->size - old_banks_off;
	out_sz = bank_offsets_off(ct_new, ch_new) + banks_bytes;
	out = calloc(1, out_sz);
	if (!out)
		return -1;

	memcpy(out, img->data, ORX_HDR_SIZE);
	orx_put_u16_le(out + 82, ct_new);
	orx_put_u16_le(out + 84, ch_new);
	orx_put_u16_le(out + 86, bk);

	/* Contacts */
	memcpy(out + contacts_off(), img->data + contacts_off(),
	       (size_t)ct * ORX_CONTACT_SIZE);
	/* Channels */
	memcpy(out + channels_off(ct_new), img->data + channels_off(ct),
	       (size_t)ch * ORX_CHANNEL_SIZE);
	/* Bank offset table + packed banks */
	if (banks_bytes)
		memcpy(out + bank_offsets_off(ct_new, ch_new), img->data + old_banks_off,
		       banks_bytes);

	if (orx_image_adopt(img, out, out_sz) != 0) {
		free(out);
		return -1;
	}
	return 0;
}

static const uint8_t *contact_ptr(const struct orx_image *img, int index)
{
	uint16_t ct, ch, bk;

	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return NULL;
	if (index < 0 || (uint16_t)index >= ct)
		return NULL;
	return img->data + contacts_off() + (size_t)index * ORX_CONTACT_SIZE;
}

static uint8_t *contact_ptr_mut(struct orx_image *img, int index)
{
	return (uint8_t *)contact_ptr(img, index);
}

static void decode_channel(const uint8_t *raw, int number, struct cps_channel *out)
{
	uint8_t mode, traits;
	uint32_t power_mw;

	memset(out, 0, sizeof(*out));
	out->number = number;
	mode = raw[0];
	traits = raw[1];
	power_mw = orx_u32_le(raw + 2);
	out->rx_hz = orx_u32_le(raw + 6);
	out->tx_hz = orx_u32_le(raw + 10);
	out->scan_list = raw[14];
	out->rx_group = raw[15];
	orx_read_str(raw + 16, ORX_STR_SIZE, out->name, sizeof(out->name));
	orx_read_str(raw + 16 + ORX_STR_SIZE, ORX_STR_SIZE, out->descr,
		     sizeof(out->descr));
	{
		const uint8_t *geo = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE;
		int zero = 1;
		for (int i = 0; i < 9; i++) {
			if (geo[i]) {
				zero = 0;
				break;
			}
		}
		if (!zero) {
			int8_t lat_i = (int8_t)geo[0];
			uint16_t lat_d = orx_u16_le(geo + 1);
			int16_t lon_i = (int16_t)orx_u16_le(geo + 3);
			uint16_t lon_d = orx_u16_le(geo + 5);
			uint16_t alt = orx_u16_le(geo + 7);
			out->has_geo = 1;
			out->lat = (double)lat_i + (double)lat_d / 10000.0;
			out->lon = (double)lon_i + (double)lon_d / 10000.0;
			out->alt_m = (int16_t)alt - 500;
		}
	}
	out->rx_only = (traits >> 2) & 1;
	out->bandwidth = traits & 0x3;
	/* Map mW → coarse 0/1/2 power levels for the shared UI. */
	if (power_mw >= 4000)
		out->tx_power = 2;
	else if (power_mw >= 1000)
		out->tx_power = 1;
	else
		out->tx_power = 0;
	out->modulation = mode; /* FM/DMR/M17 as backend-defined */
	out->empty = out->name[0] == '\0' && out->rx_hz == 0;

	if (mode == ORX_MODE_FM) {
		const uint8_t *info = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE + 9;
		out->rx_tone = tone_from_fm_byte(info[0]);
		out->tx_tone = tone_from_fm_byte(info[1]);
	} else if (mode == ORX_MODE_DMR) {
		const uint8_t *info = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE + 9;
		/* RX CC in high nibble, TX in low; expose RX (or shared). */
		out->color_code = (info[0] >> 4) & 0x0f;
		out->timeslot = info[1] ? info[1] : 1;
		out->contact = (int)orx_u16_le(info + 2);
		if (out->contact >= 0)
			out->contact += 1; /* expose 1-based */
	} else if (mode == ORX_MODE_M17) {
		const uint8_t *info = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE + 9;
		out->color_code = (info[0] >> 4) & 0x0f; /* RX CAN */
		out->m17_mode = info[1] & 0x0f;
		out->m17_encr = (info[1] >> 4) & 0x0f;
		out->m17_gps = info[2] ? 1 : 0;
		out->contact = (int)orx_u16_le(info + 3);
		if (out->contact >= 0)
			out->contact += 1;
		if (out->m17_mode == 0)
			out->m17_mode = 1; /* digital voice default */
	}
}

static void encode_channel_common(uint8_t *raw, const struct cps_channel *in)
{
	uint8_t traits;
	uint32_t power_mw;

	memset(raw, 0, ORX_CHANNEL_SIZE);
	raw[0] = (uint8_t)(in->modulation >= ORX_MODE_FM && in->modulation <= ORX_MODE_M17
				   ? in->modulation
				   : ORX_MODE_FM);
	traits = (uint8_t)((in->bandwidth & 0x3) | ((in->rx_only ? 1 : 0) << 2));
	raw[1] = traits;
	if (in->tx_power >= 2)
		power_mw = 5000;
	else if (in->tx_power == 1)
		power_mw = 2000;
	else
		power_mw = 500;
	orx_put_u32_le(raw + 2, power_mw);
	orx_put_u32_le(raw + 6, in->rx_hz);
	orx_put_u32_le(raw + 10, in->tx_hz);
	raw[14] = in->scan_list > 0 ? (uint8_t)in->scan_list : 0;
	raw[15] = in->rx_group > 0 ? (uint8_t)in->rx_group : 0;
	orx_write_str(raw + 16, ORX_STR_SIZE, in->name);
	orx_write_str(raw + 16 + ORX_STR_SIZE, ORX_STR_SIZE, in->descr);
	if (in->has_geo) {
		uint8_t *geo = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE;
		double lat = in->lat;
		double lon = in->lon;
		int lat_i, lon_i;
		long lat_d, lon_d;
		int alt;

		lat_i = (int)floor(lat);
		lon_i = (int)floor(lon);
		lat_d = lround((lat - (double)lat_i) * 10000.0);
		lon_d = lround((lon - (double)lon_i) * 10000.0);
		if (lat_d >= 10000) {
			lat_i++;
			lat_d = 0;
		}
		if (lon_d >= 10000) {
			lon_i++;
			lon_d = 0;
		}
		if (lat_i < -128)
			lat_i = -128;
		if (lat_i > 127)
			lat_i = 127;
		if (lon_i < -32768)
			lon_i = -32768;
		if (lon_i > 32767)
			lon_i = 32767;
		alt = (int)in->alt_m + 500;
		if (alt < 0)
			alt = 0;
		if (alt > 65535)
			alt = 65535;
		geo[0] = (uint8_t)(int8_t)lat_i;
		orx_put_u16_le(geo + 1, (uint16_t)lat_d);
		orx_put_u16_le(geo + 3, (uint16_t)(int16_t)lon_i);
		orx_put_u16_le(geo + 5, (uint16_t)lon_d);
		orx_put_u16_le(geo + 7, (uint16_t)alt);
	}
	{
		uint8_t *info = raw + 16 + ORX_STR_SIZE + ORX_STR_SIZE + 9;
		if (raw[0] == ORX_MODE_FM) {
			info[0] = fm_byte_from_tone(in->rx_tone);
			info[1] = fm_byte_from_tone(in->tx_tone);
		} else if (raw[0] == ORX_MODE_DMR) {
			uint8_t cc = in->color_code & 0x0f;
			info[0] = (uint8_t)((cc << 4) | cc); /* same RX/TX CC */
			info[1] = in->timeslot == 2 ? 2 : 1;
			orx_put_u16_le(info + 2,
				       in->contact > 0 ? (uint16_t)(in->contact - 1) : 0);
		} else if (raw[0] == ORX_MODE_M17) {
			uint8_t can = in->color_code & 0x0f;
			uint8_t mode = in->m17_mode >= 1 && in->m17_mode <= 3
					       ? in->m17_mode
					       : 1;
			uint8_t encr = in->m17_encr <= 2 ? in->m17_encr : 0;
			info[0] = (uint8_t)((can << 4) | can);
			info[1] = (uint8_t)((encr << 4) | mode);
			info[2] = in->m17_gps ? 1 : 0;
			orx_put_u16_le(info + 3,
				       in->contact > 0 ? (uint16_t)(in->contact - 1) : 0);
		}
	}
}

int orx_list_channels(const struct orx_image *img, struct cps_channel *out, size_t cap)
{
	uint16_t ct, ch, bk;
	size_t n = 0;

	if (hdr_counts(img, &ct, &ch, &bk) != 0 || !out)
		return -1;
	for (uint16_t i = 0; i < ch && n < cap; i++) {
		const uint8_t *raw = channel_ptr(img, (int)i);
		if (!raw)
			break;
		decode_channel(raw, (int)i + 1, &out[n]);
		if (!out[n].empty)
			n++;
	}
	return (int)n;
}

int orx_get_channel(const struct orx_image *img, int number, struct cps_channel *out)
{
	const uint8_t *raw;

	if (!out || number < 1)
		return -1;
	raw = channel_ptr(img, number - 1);
	if (!raw)
		return -1;
	decode_channel(raw, number, out);
	return 0;
}

int orx_put_channel(struct orx_image *img, const struct cps_channel *in)
{
	uint8_t *raw;
	uint16_t ct, ch, bk;

	if (!img || !in || in->number < 1)
		return -1;
	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return -1;
	if ((uint16_t)in->number > ch) {
		if (orx_ensure_counts(img, ct, (uint16_t)in->number) != 0)
			return -1;
	}
	raw = channel_ptr_mut(img, in->number - 1);
	if (!raw)
		return -1;
	encode_channel_common(raw, in);
	return 0;
}

int orx_list_contacts(const struct orx_image *img, struct cps_contact *out, size_t cap)
{
	uint16_t ct, ch, bk;
	size_t n = 0;

	if (hdr_counts(img, &ct, &ch, &bk) != 0 || !out)
		return -1;
	for (uint16_t i = 0; i < ct && n < cap; i++) {
		const uint8_t *raw = contact_ptr(img, (int)i);
		uint8_t mode;

		if (!raw)
			break;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		orx_read_str(raw, ORX_STR_SIZE, out[n].name, sizeof(out[n].name));
		mode = raw[ORX_STR_SIZE];
		out[n].mode = mode;
		if (mode == ORX_MODE_DMR) {
			out[n].id = orx_u32_le(raw + ORX_STR_SIZE + 1);
			out[n].type = raw[ORX_STR_SIZE + 1 + 4] & 0x3;
			if (out[n].type == 0)
				out[n].type = 1; /* GROUP → cps group */
			else if (out[n].type == 1)
				out[n].type = 0; /* PRIVATE → cps private */
			/* ALL(2) stays 2 */
		} else if (mode == ORX_MODE_M17) {
			orx_m17_addr_to_callsign(raw + ORX_STR_SIZE + 1, out[n].callsign,
						 sizeof(out[n].callsign));
			out[n].type = 0;
		}
		if (out[n].name[0] || out[n].id || out[n].callsign[0])
			n++;
	}
	return (int)n;
}

int orx_put_contact(struct orx_image *img, const struct cps_contact *in)
{
	uint8_t *raw;
	uint8_t ctype;
	uint16_t ct, ch, bk;

	if (!img || !in || in->number < 1)
		return -1;
	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return -1;
	if ((uint16_t)in->number > ct) {
		if (orx_ensure_counts(img, (uint16_t)in->number, ch) != 0)
			return -1;
	}
	raw = contact_ptr_mut(img, in->number - 1);
	if (!raw)
		return -1;
	memset(raw, 0, ORX_CONTACT_SIZE);
	orx_write_str(raw, ORX_STR_SIZE, in->name);
	if (in->mode == ORX_MODE_M17 ||
	    (in->mode == 0 && in->callsign[0] && !in->id)) {
		uint8_t addr[6];

		raw[ORX_STR_SIZE] = ORX_MODE_M17;
		if (orx_m17_callsign_to_addr(in->callsign, addr) != 0)
			return -1;
		memcpy(raw + ORX_STR_SIZE + 1, addr, 6);
	} else {
		raw[ORX_STR_SIZE] = ORX_MODE_DMR;
		orx_put_u32_le(raw + ORX_STR_SIZE + 1, in->id);
		if (in->type == 0)
			ctype = 1; /* private */
		else if (in->type == 1)
			ctype = 0; /* group */
		else
			ctype = 2; /* all */
		raw[ORX_STR_SIZE + 1 + 4] = ctype;
	}
	return 0;
}

int orx_list_zones(const struct orx_image *img, struct cps_zone *out, size_t cap)
{
	uint16_t ct, ch, bk;
	size_t n = 0;
	size_t boff, doff;

	if (hdr_counts(img, &ct, &ch, &bk) != 0 || !out)
		return -1;
	boff = bank_offsets_off(ct, ch);
	doff = banks_data_off(ct, ch, bk);
	for (uint16_t i = 0; i < bk && n < cap; i++) {
		uint32_t off = orx_u32_le(img->data + boff + (size_t)i * 4);
		const uint8_t *hdr;
		uint16_t nch;
		size_t base;

		memset(&out[n], 0, sizeof(out[n]));
		out[n].number = (int)i + 1;
		if (doff + off + 34 > img->size)
			continue;
		base = doff + off;
		hdr = img->data + base;
		orx_read_str(hdr, ORX_STR_SIZE, out[n].name, sizeof(out[n].name));
		nch = orx_u16_le(hdr + ORX_STR_SIZE);
		out[n].nchannels = 0;
		for (uint16_t j = 0; j < nch && out[n].nchannels < CPS_MAX_ZONE_CHANNELS;
		     j++) {
			size_t ioff = base + 34 + (size_t)j * 2;
			uint16_t cidx;

			if (ioff + 2 > img->size)
				break;
			cidx = orx_u16_le(img->data + ioff);
			/* OpenRTX stores channel indices; expose 1-based. */
			out[n].channels[out[n].nchannels++] = (int)cidx + 1;
		}
		if (out[n].name[0] || out[n].nchannels > 0)
			n++;
	}
	return (int)n;
}

int orx_get_zone(const struct orx_image *img, int number, struct cps_zone *out)
{
	struct cps_zone tmp[64];
	int n;

	if (!out || number < 1)
		return -1;
	n = orx_list_zones(img, tmp, 64);
	for (int i = 0; i < n; i++) {
		if (tmp[i].number == number) {
			*out = tmp[i];
			return 0;
		}
	}
	return -1;
}

int orx_put_zone(struct orx_image *img, const struct cps_zone *in)
{
	uint16_t ct, ch, bk;
	size_t prefix;
	uint16_t new_bk;
	int target;
	int nch_in;
	size_t banks_bytes = 0;
	uint8_t *bank_blob = NULL;
	uint32_t *offsets = NULL;
	uint8_t *out = NULL;
	size_t out_sz;
	size_t w;

	if (!img || !in || in->number < 1 || !orx_image_valid(img))
		return -1;
	if (hdr_counts(img, &ct, &ch, &bk) != 0)
		return -1;

	target = in->number - 1;
	nch_in = in->nchannels;
	if (nch_in < 0)
		nch_in = 0;
	if (nch_in > CPS_MAX_ZONE_CHANNELS)
		nch_in = CPS_MAX_ZONE_CHANNELS;

	/* Allow appending one new bank at the end. */
	if (target > (int)bk)
		return -1;
	new_bk = (target == (int)bk) ? (uint16_t)(bk + 1) : bk;
	/* Deleting the last bank (empty name + no members) shrinks b_count. */
	if (bk > 0 && target == (int)bk - 1 && nch_in == 0 &&
	    (!in->name[0]) && target >= 0) {
		new_bk = (uint16_t)(bk - 1);
		/* Rebuild without the last bank. */
		target = -1;
	}

	offsets = calloc(new_bk ? new_bk : 1, sizeof(uint32_t));
	if (!offsets)
		return -1;

	/* First pass: compute packed bank sizes / offsets. */
	for (uint16_t i = 0; i < new_bk; i++) {
		uint16_t nch;
		size_t need;

		offsets[i] = (uint32_t)banks_bytes;
		if ((int)i == target) {
			nch = (uint16_t)nch_in;
		} else if (i < bk) {
			size_t boff = bank_offsets_off(ct, ch);
			size_t doff = banks_data_off(ct, ch, bk);
			uint32_t off = orx_u32_le(img->data + boff + (size_t)i * 4);
			const uint8_t *hdr;

			if (doff + off + 34 > img->size) {
				free(offsets);
				return -1;
			}
			hdr = img->data + doff + off;
			nch = orx_u16_le(hdr + ORX_STR_SIZE);
		} else {
			nch = 0;
		}
		need = 34 + (size_t)nch * 2;
		banks_bytes += need;
	}
	if (new_bk == 0)
		banks_bytes = 0;

	bank_blob = calloc(1, banks_bytes ? banks_bytes : 1);
	if (!bank_blob) {
		free(offsets);
		return -1;
	}

	/* Second pass: write packed banks. */
	for (uint16_t i = 0; i < new_bk; i++) {
		uint8_t *dst = bank_blob + offsets[i];
		uint16_t nch;

		if ((int)i == target) {
			nch = (uint16_t)nch_in;
			orx_write_str(dst, ORX_STR_SIZE, in->name);
			orx_put_u16_le(dst + ORX_STR_SIZE, nch);
			for (int j = 0; j < (int)nch; j++) {
				uint16_t cidx =
					in->channels[j] > 0 ? (uint16_t)(in->channels[j] - 1) : 0;
				orx_put_u16_le(dst + 34 + (size_t)j * 2, cidx);
			}
		} else {
			size_t boff = bank_offsets_off(ct, ch);
			size_t doff = banks_data_off(ct, ch, bk);
			uint32_t off = orx_u32_le(img->data + boff + (size_t)i * 4);
			const uint8_t *hdr = img->data + doff + off;
			size_t need;

			nch = orx_u16_le(hdr + ORX_STR_SIZE);
			need = 34 + (size_t)nch * 2;
			memcpy(dst, hdr, need);
		}
	}

	prefix = channels_off(ct) + (size_t)ch * ORX_CHANNEL_SIZE;
	out_sz = prefix + (size_t)new_bk * 4 + banks_bytes;
	out = malloc(out_sz);
	if (!out) {
		free(bank_blob);
		free(offsets);
		return -1;
	}
	memcpy(out, img->data, prefix);
	orx_put_u16_le(out + 86, new_bk);
	w = prefix;
	for (uint16_t i = 0; i < new_bk; i++) {
		orx_put_u32_le(out + w, offsets[i]);
		w += 4;
	}
	if (banks_bytes)
		memcpy(out + w, bank_blob, banks_bytes);

	free(bank_blob);
	free(offsets);
	if (orx_image_adopt(img, out, out_sz) != 0) {
		free(out);
		return -1;
	}
	return 0;
}

int orx_get_settings(const struct orx_image *img, struct cps_settings *out)
{
	if (!orx_image_valid(img) || !out)
		return -1;
	memset(out, 0, sizeof(*out));
	/* Reuse intro lines for OBCF header author / description. */
	orx_read_str(img->data + 10, ORX_STR_SIZE, out->intro_line1,
		     sizeof(out->intro_line1));
	orx_read_str(img->data + 42, ORX_STR_SIZE, out->intro_line2,
		     sizeof(out->intro_line2));
	return 0;
}

int orx_put_settings(struct orx_image *img, const struct cps_settings *in)
{
	if (!orx_image_valid(img) || !in || !img->data)
		return -1;
	orx_write_str(img->data + 10, ORX_STR_SIZE, in->intro_line1);
	orx_write_str(img->data + 42, ORX_STR_SIZE, in->intro_line2);
	orx_put_u64_le(img->data + 74, (uint64_t)time(NULL));
	return 0;
}
