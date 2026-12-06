#ifndef RADIODDITY_IMAGE_H
#define RADIODDITY_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define RD_IMAGE_MAGIC   "RDCP"
#define RD_IMAGE_VERSION 1

/* GD-77 / RD-5R codeplug segments (qdmr). */
#define RD_SEG0_ADDR 0x00080u
#define RD_SEG0_SIZE 0x07b80u
#define RD_SEG1_ADDR 0x08000u
#define RD_SEG1_SIZE 0x16b00u

enum rd_model {
	RD_MODEL_GD77 = 0,
	RD_MODEL_RD5R = 1,
};

struct rd_image {
	uint32_t version;
	enum rd_model model;
	char model_name[32];
	uint8_t *seg0;
	uint8_t *seg1;
	int have;
};

void rd_image_init(struct rd_image *img);
void rd_image_free(struct rd_image *img);
int rd_image_alloc(struct rd_image *img);
/* Move ownership of src into dst; src is left empty. */
void rd_image_steal(struct rd_image *dst, struct rd_image *src);

const uint8_t *rd_image_ptr(const struct rd_image *img, uint32_t addr,
			    uint32_t need);
uint8_t *rd_image_ptr_mut(struct rd_image *img, uint32_t addr, uint32_t need);

int rd_image_save(const struct rd_image *img, const char *path);
int rd_image_load(struct rd_image *img, const char *path);

enum rd_model rd_model_from_id(const char *id);
void rd_model_set_name(struct rd_image *img, enum rd_model model);

#endif /* RADIODDITY_IMAGE_H */
