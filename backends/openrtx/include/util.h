#ifndef ORX_UTIL_H
#define ORX_UTIL_H

#include <stddef.h>
#include <stdint.h>

uint16_t orx_crc16_aug_ccitt(const uint8_t *data, size_t len);

uint32_t orx_u32_le(const uint8_t *p);
void orx_put_u32_le(uint8_t *p, uint32_t v);
uint16_t orx_u16_le(const uint8_t *p);
void orx_put_u16_le(uint8_t *p, uint16_t v);
uint64_t orx_u64_le(const uint8_t *p);
void orx_put_u64_le(uint8_t *p, uint64_t v);

void orx_read_str(const uint8_t *p, size_t n, char *out, size_t out_sz);
void orx_write_str(uint8_t *p, size_t n, const char *s);

/* M17 base-40 callsign ↔ 6-byte big-endian address (spec appendix A). */
void orx_m17_addr_to_callsign(const uint8_t addr[6], char *out, size_t out_sz);
int orx_m17_callsign_to_addr(const char *callsign, uint8_t addr[6]);

#endif
