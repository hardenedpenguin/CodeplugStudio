#ifndef TYT_UTIL_H
#define TYT_UTIL_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t tyt_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline void tyt_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline uint32_t tyt_u24_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

static inline void tyt_put_u24_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
}

static inline uint32_t tyt_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static inline void tyt_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

static inline uint8_t tyt_get_bits(uint8_t byte, unsigned start, unsigned width)
{
	return (uint8_t)((byte >> start) & ((1u << width) - 1u));
}

static inline void tyt_set_bits(uint8_t *byte, unsigned start, unsigned width, uint8_t val)
{
	uint8_t mask = (uint8_t)(((1u << width) - 1u) << start);
	*byte = (uint8_t)((*byte & ~mask) | ((val << start) & mask));
}

/* 8-digit BCD little-endian → decimal (×10 Hz units for TYT freqs). */
uint32_t tyt_bcd8_le_get(const uint8_t *p);
void tyt_bcd8_le_set(uint8_t *p, uint32_t val);

/* UTF-16LE name → UTF-8 (ASCII subset for UI). */
void tyt_read_name(const uint8_t *p, size_t nchars, char *out, size_t out_sz);
void tyt_write_name(uint8_t *p, size_t nchars, const char *name);

/* TYT tone table ↔ 0.1 Hz CTCSS units (0 = none). */
uint16_t tyt_decode_tone(uint16_t raw);
uint16_t tyt_encode_tone(uint16_t tenth_hz);

#endif /* TYT_UTIL_H */
