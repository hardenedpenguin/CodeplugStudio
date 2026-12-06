#ifndef DR1801UV_IMAGE_H
#define DR1801UV_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#include "protocol.h"

#define DR_IMAGE_MAGIC   "D18C"
#define DR_IMAGE_VERSION 1
#define DR_CH_BANK       0x0a65cu
#define DR_CH_SIZE       0x34u
#define DR_CH_NAME_OFF   0xd004u
#define DR_CH_NAME_LEN   20u
#define DR_CH_MAX        1024u

struct dr_image {
	uint32_t version;
	char model_name[32];
	uint8_t *data;
	int have;
};

void dr_image_init(struct dr_image *img);
void dr_image_free(struct dr_image *img);
void dr_image_steal(struct dr_image *dst, struct dr_image *src);
int dr_image_alloc(struct dr_image *img);

const uint8_t *dr_image_ptr(const struct dr_image *img, uint32_t addr,
			    uint32_t need);
uint8_t *dr_image_ptr_mut(struct dr_image *img, uint32_t addr, uint32_t need);

int dr_image_save(const struct dr_image *img, const char *path);
int dr_image_load(struct dr_image *img, const char *path);

#endif /* DR1801UV_IMAGE_H */
