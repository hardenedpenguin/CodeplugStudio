#include "util.h"

#include <stdio.h>
#include <string.h>

uint32_t tyt_bcd8_le_get(const uint8_t *p)
{
	uint32_t val = tyt_u32_le(p);
	return (val & 0xf) + ((val >> 4) & 0xf) * 10u + ((val >> 8) & 0xf) * 100u +
	       ((val >> 12) & 0xf) * 1000u + ((val >> 16) & 0xf) * 10000u +
	       ((val >> 20) & 0xf) * 100000u + ((val >> 24) & 0xf) * 1000000u +
	       ((val >> 28) & 0xf) * 10000000u;
}

void tyt_bcd8_le_set(uint8_t *p, uint32_t val)
{
	uint32_t bcd = 0;
	for (int i = 0; i < 8; i++) {
		bcd |= (val % 10) << (i * 4);
		val /= 10;
	}
	tyt_put_u32_le(p, bcd);
}

void tyt_read_name(const uint8_t *p, size_t nchars, char *out, size_t out_sz)
{
	size_t o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (size_t i = 0; i < nchars && o + 1 < out_sz; i++) {
		uint16_t c = tyt_u16_le(p + i * 2);
		if (c == 0 || c == 0xffff)
			break;
		if (c < 0x80)
			out[o++] = (char)c;
		else
			out[o++] = '?';
	}
	out[o] = '\0';
}

void tyt_write_name(uint8_t *p, size_t nchars, const char *name)
{
	size_t i = 0;
	memset(p, 0, nchars * 2);
	if (!name)
		return;
	for (; name[i] && i < nchars; i++)
		tyt_put_u16_le(p + i * 2, (uint16_t)(unsigned char)name[i]);
}

uint16_t tyt_decode_tone(uint16_t data)
{
	unsigned tag, a, b, c, d, val;

	if (data == 0xffff)
		return 0;
	tag = data >> 14;
	a = (data >> 12) & 3;
	b = (data >> 8) & 15;
	c = (data >> 4) & 15;
	d = data & 15;
	switch (tag) {
	case 0: /* CTCSS ×0.1 Hz */
		val = a * 1000 + b * 100 + c * 10 + d;
		return (uint16_t)val;
	case 2: /* DCS N — store as 0 for now (UI uses CTCSS units) */
	case 3:
		return 0;
	default:
		return 0;
	}
}

uint16_t tyt_encode_tone(uint16_t tenth_hz)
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
