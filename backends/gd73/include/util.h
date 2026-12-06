#ifndef GD73_UTIL_H
#define GD73_UTIL_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t gd_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline void gd_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static inline uint32_t gd_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static inline void gd_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

void gd_read_unicode(const uint8_t *p, size_t nchars, char *out, size_t out_sz);
void gd_write_unicode(uint8_t *p, size_t nchars, const char *name);

uint16_t gd_decode_tone(const uint8_t *raw); /* mode@0, ctcss@1, dcs@2 → tenth-Hz */
void gd_encode_tone(uint8_t *raw, uint16_t tenth_hz);

#endif /* GD73_UTIL_H */
