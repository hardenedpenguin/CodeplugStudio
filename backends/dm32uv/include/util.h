#ifndef DM32UV_UTIL_H
#define DM32UV_UTIL_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t dm_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline void dm_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline uint32_t dm_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static inline void dm_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

static inline uint32_t dm_u24_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

static inline void dm_put_u24_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
}

static inline int dm_bit_get(const uint8_t *p, unsigned byte, unsigned bit)
{
	return (p[byte] >> bit) & 1;
}

static inline void dm_bit_set(uint8_t *p, unsigned byte, unsigned bit, int on)
{
	if (on)
		p[byte] |= (uint8_t)(1u << bit);
	else
		p[byte] &= (uint8_t)~(1u << bit);
}

static inline unsigned dm_uN_get(const uint8_t *p, unsigned byte, unsigned bit,
				 unsigned width)
{
	unsigned v = 0;
	for (unsigned i = 0; i < width; i++)
		v |= (unsigned)dm_bit_get(p, byte, bit + i) << i;
	return v;
}

static inline void dm_uN_set(uint8_t *p, unsigned byte, unsigned bit,
			     unsigned width, unsigned val)
{
	for (unsigned i = 0; i < width; i++)
		dm_bit_set(p, byte, bit + i, (val >> i) & 1);
}

uint32_t dm_bcd8_le_get(const uint8_t *p);
void dm_bcd8_le_set(uint8_t *p, uint32_t val);

void dm_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz);
void dm_write_ascii(uint8_t *p, size_t n, const char *name);

uint16_t dm_decode_tone(uint16_t data);
uint16_t dm_encode_tone(uint16_t tenth_hz);

#endif /* DM32UV_UTIL_H */
