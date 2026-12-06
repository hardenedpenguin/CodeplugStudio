#ifndef DM32UV_IMAGE_H
#define DM32UV_IMAGE_H

#include "protocol.h"

#include <stddef.h>
#include <stdint.h>

#define DM_IMAGE_MAGIC   "D32C"
#define DM_IMAGE_VERSION 1
#define DM_MAX_BLOCKS    128

struct dm_block {
	uint32_t virt;
	uint32_t phys;
	uint8_t data[DM_BLOCK];
};

struct dm_image {
	uint32_t version;
	char model_name[32];
	char fw_version[32];
	uint32_t cp_lo;
	uint32_t cp_hi;
	struct dm_block blocks[DM_MAX_BLOCKS];
	int n_blocks;
	int have;
};

void dm_image_init(struct dm_image *img);
void dm_image_free(struct dm_image *img);
void dm_image_steal(struct dm_image *dst, struct dm_image *src);

uint8_t *dm_image_block_mut(struct dm_image *img, uint32_t virt);
const uint8_t *dm_image_block(const struct dm_image *img, uint32_t virt);
uint8_t *dm_image_ptr_mut(struct dm_image *img, uint32_t addr, uint32_t need);
const uint8_t *dm_image_ptr(const struct dm_image *img, uint32_t addr,
			    uint32_t need);
int dm_image_ensure_block(struct dm_image *img, uint32_t virt);

int dm_image_save(const struct dm_image *img, const char *path);
int dm_image_load(struct dm_image *img, const char *path);

#endif /* DM32UV_IMAGE_H */
