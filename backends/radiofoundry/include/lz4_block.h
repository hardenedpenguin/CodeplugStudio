#ifndef RADIOFOUNDRY_LZ4_BLOCK_H
#define RADIOFOUNDRY_LZ4_BLOCK_H

#include <stddef.h>
#include <stdint.h>

/* Decode one LZ4 block (no frame header) into exactly dst_cap bytes. */
int rf_lz4_decode(const uint8_t *src, size_t src_len, uint8_t *dst,
		  size_t dst_cap);

/*
 * Encode one LZ4 block (greedy). dst_cap must hold worst case
 * (~dst_cap + dst_cap/255 + 16). Returns encoded length or -1.
 */
int rf_lz4_encode(const uint8_t *src, size_t src_len, uint8_t *dst,
		  size_t dst_cap);

#endif /* RADIOFOUNDRY_LZ4_BLOCK_H */
