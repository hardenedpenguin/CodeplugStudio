#include "util.h"

#include <string.h>

uint32_t dm_bcd8_le_get(const uint8_t *p)
{
	uint32_t val = dm_u32_le(p);
	return (val & 0xf) + ((val >> 4) & 0xf) * 10u + ((val >> 8) & 0xf) * 100u +
	       ((val >> 12) & 0xf) * 1000u + ((val >> 16) & 0xf) * 10000u +
	       ((val >> 20) & 0xf) * 100000u + ((val >> 24) & 0xf) * 1000000u +
	       ((val >> 28) & 0xf) * 10000000u;
}

void dm_bcd8_le_set(uint8_t *p, uint32_t val)
{
	uint32_t bcd = 0;
	for (int i = 0; i < 8; i++) {
		bcd |= (val % 10) << (i * 4);
		val /= 10;
	}
	dm_put_u32_le(p, bcd);
}

void dm_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz)
{
	size_t o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (size_t i = 0; i < n && o + 1 < out_sz; i++) {
		if (p[i] == 0x00)
			break;
		out[o++] = (char)p[i];
	}
	out[o] = '\0';
}

void dm_write_ascii(uint8_t *p, size_t n, const char *name)
{
	size_t i = 0;
	memset(p, 0, n);
	if (!name)
		return;
	for (; name[i] && i < n; i++)
		p[i] = (uint8_t)name[i];
}

uint16_t dm_decode_tone(uint16_t data)
{
	unsigned type, a, b, c, d, val;

	if (data == 0xffff)
		return 0;
	type = data >> 14;
	data = (uint16_t)(data & 0x3fff);
	if (type == 2 || type == 3)
		return 0; /* DCS — not modeled */
	a = (data >> 12) & 0xf;
	b = (data >> 8) & 0xf;
	c = (data >> 4) & 0xf;
	d = data & 0xf;
	/* Stored as Hz*10 in the BCD nibbles → tenth-Hz. */
	val = a * 1000 + b * 100 + c * 10 + d;
	return (uint16_t)val;
}

uint16_t dm_encode_tone(uint16_t tenth_hz)
{
	unsigned a, b, c, d, val;

	if (tenth_hz == 0)
		return 0xffff;
	val = tenth_hz;
	a = val / 1000;
	b = (val / 100) % 10;
	c = (val / 10) % 10;
	d = val % 10;
	return (uint16_t)((a << 12) | (b << 8) | (c << 4) | d);
}
