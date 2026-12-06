#include "util.h"

#include <string.h>

uint32_t ogd_bcd8_le_get(const uint8_t *p)
{
	uint32_t val = ogd_u32_le(p);
	return (val & 0xf) + ((val >> 4) & 0xf) * 10u + ((val >> 8) & 0xf) * 100u +
	       ((val >> 12) & 0xf) * 1000u + ((val >> 16) & 0xf) * 10000u +
	       ((val >> 20) & 0xf) * 100000u + ((val >> 24) & 0xf) * 1000000u +
	       ((val >> 28) & 0xf) * 10000000u;
}

void ogd_bcd8_le_set(uint8_t *p, uint32_t val)
{
	uint32_t bcd = 0;
	for (int i = 0; i < 8; i++) {
		bcd |= (val % 10) << (i * 4);
		val /= 10;
	}
	ogd_put_u32_le(p, bcd);
}

uint32_t ogd_bcd8_be_get(const uint8_t *p)
{
	uint32_t val = ogd_u32_be(p);
	return (val & 0xf) + ((val >> 4) & 0xf) * 10u + ((val >> 8) & 0xf) * 100u +
	       ((val >> 12) & 0xf) * 1000u + ((val >> 16) & 0xf) * 10000u +
	       ((val >> 20) & 0xf) * 100000u + ((val >> 24) & 0xf) * 1000000u +
	       ((val >> 28) & 0xf) * 10000000u;
}

void ogd_bcd8_be_set(uint8_t *p, uint32_t val)
{
	uint32_t bcd = 0;
	for (int i = 0; i < 8; i++) {
		bcd |= (val % 10) << (i * 4);
		val /= 10;
	}
	ogd_put_u32_be(p, bcd);
}

void ogd_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz)
{
	size_t o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (size_t i = 0; i < n && o + 1 < out_sz; i++) {
		if (p[i] == 0xff || p[i] == 0x00)
			break;
		out[o++] = (char)p[i];
	}
	out[o] = '\0';
}

void ogd_write_ascii(uint8_t *p, size_t n, const char *name)
{
	size_t i = 0;
	memset(p, 0xff, n);
	if (!name)
		return;
	for (; name[i] && i < n; i++)
		p[i] = (uint8_t)name[i];
}

uint16_t ogd_decode_tone(uint16_t data)
{
	unsigned tag, a, b, c, d, val;

	if (data == 0xffff)
		return 0;
	tag = data >> 14;
	a = (data >> 12) & 3;
	b = (data >> 8) & 15;
	c = (data >> 4) & 15;
	d = data & 15;
	if (tag == 2 || tag == 3)
		return 0; /* DCS — not modeled in cps_channel yet */
	val = a * 1000 + b * 100 + c * 10 + d;
	return (uint16_t)val;
}

uint16_t ogd_encode_tone(uint16_t tenth_hz)
{
	unsigned a, b, c, d, val;

	if (tenth_hz == 0)
		return 0xffff;
	val = tenth_hz;
	a = val / 1000;
	b = (val / 100) % 10;
	c = (val / 10) % 10;
	d = val % 10;
	return (uint16_t)((0u << 14) | (a << 12) | (b << 8) | (c << 4) | d);
}
