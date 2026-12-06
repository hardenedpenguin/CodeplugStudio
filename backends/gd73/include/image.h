#ifndef GD73_IMAGE_H
#define GD73_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#define GD73_IMAGE_MAGIC   "G73C"
#define GD73_IMAGE_VERSION 1
#define GD73_IMAGE_SIZE    0x22014u
#define GD73_CH_BANK       0x00d4cu
#define GD73_CH_SIZE       0x46u
#define GD73_CH_MAX        1024u

struct gd73_image {
	uint32_t version;
	char model_name[32];
	uint8_t *data;
	int have;
};

void gd73_image_init(struct gd73_image *img);
void gd73_image_free(struct gd73_image *img);
void gd73_image_steal(struct gd73_image *dst, struct gd73_image *src);
int gd73_image_alloc(struct gd73_image *img);

const uint8_t *gd73_image_ptr(const struct gd73_image *img, uint32_t addr,
			      uint32_t need);
uint8_t *gd73_image_ptr_mut(struct gd73_image *img, uint32_t addr,
			    uint32_t need);

int gd73_image_save(const struct gd73_image *img, const char *path);
int gd73_image_load(struct gd73_image *img, const char *path);

#endif /* GD73_IMAGE_H */
