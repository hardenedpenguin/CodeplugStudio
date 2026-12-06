#ifndef DR1801UV_UTIL_H
#define DR1801UV_UTIL_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t dr_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline void dr_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline uint32_t dr_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static inline void dr_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

static inline void dr_put_u16_be(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)((v >> 8) & 0xff);
	p[1] = (uint8_t)(v & 0xff);
}

static inline uint16_t dr_u16_be(const uint8_t *p)
{
	return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

static inline void dr_put_u32_be(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)((v >> 24) & 0xff);
	p[1] = (uint8_t)((v >> 16) & 0xff);
	p[2] = (uint8_t)((v >> 8) & 0xff);
	p[3] = (uint8_t)(v & 0xff);
}

static inline uint32_t dr_u32_be(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
	       ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

void dr_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz);
void dr_write_ascii(uint8_t *p, size_t n, const char *name);

/* type@0: 0 none 1 CTCSS 2 DCS; code LE @ -2 relative handled by caller */
uint16_t dr_decode_tone(uint16_t code, uint8_t type);
void dr_encode_tone(uint16_t *code, uint8_t *type, uint16_t tenth_hz);

#endif /* DR1801UV_UTIL_H */
