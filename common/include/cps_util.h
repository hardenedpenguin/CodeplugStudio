#ifndef CPS_UTIL_H
#define CPS_UTIL_H

#include <stddef.h>
#include <stdint.h>

char *cps_strdup(const char *s);
int cps_write_file(const char *path, const void *data, size_t len);
int cps_read_file(const char *path, void *data, size_t len, size_t *got);

uint32_t cps_get_u32_be(const uint8_t *p);
uint32_t cps_get_u32_le(const uint8_t *p);
uint16_t cps_get_u16_le(const uint8_t *p);
void cps_put_u32_be(uint8_t *p, uint32_t v);
void cps_put_u32_le(uint8_t *p, uint32_t v);
void cps_put_u16_le(uint8_t *p, uint16_t v);

#endif /* CPS_UTIL_H */
