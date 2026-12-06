#ifndef RADIODDITY_UTIL_H
#define RADIODDITY_UTIL_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t rd_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline void rd_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline uint32_t rd_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static inline void rd_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

uint32_t rd_bcd8_le_get(const uint8_t *p);
void rd_bcd8_le_set(uint8_t *p, uint32_t val);

/* Contact DMR IDs are BCD8 big-endian (qdmr ContactElement). */
uint32_t rd_bcd8_be_get(const uint8_t *p);
void rd_bcd8_be_set(uint8_t *p, uint32_t val);

static inline uint32_t rd_u32_be(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
	       ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline void rd_put_u32_be(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)((v >> 24) & 0xff);
	p[1] = (uint8_t)((v >> 16) & 0xff);
	p[2] = (uint8_t)((v >> 8) & 0xff);
	p[3] = (uint8_t)(v & 0xff);
}

/* ASCII name padded with 0xff (Radioddity). */
void rd_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz);
void rd_write_ascii(uint8_t *p, size_t n, const char *name);

/* CTCSS/DCS tone table used by Radioddity/TYT (tenth-Hz in cps_channel). */
uint16_t rd_decode_tone(uint16_t data);
uint16_t rd_encode_tone(uint16_t tenth_hz);

static inline int rd_bit_get(const uint8_t *p, unsigned byte, unsigned bit)
{
	return (p[byte] >> bit) & 1;
}

static inline void rd_bit_set(uint8_t *p, unsigned byte, unsigned bit, int on)
{
	if (on)
		p[byte] |= (uint8_t)(1u << bit);
	else
		p[byte] &= (uint8_t)~(1u << bit);
}

#endif /* RADIODDITY_UTIL_H */
