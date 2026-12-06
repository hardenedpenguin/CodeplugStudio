#ifndef ORX_IMAGE_H
#define ORX_IMAGE_H

#include <stddef.h>
#include <stdint.h>

/* In-memory OpenRTX Binary CPS (.rtxc) image. */
struct orx_image {
	uint8_t *data;
	size_t size;
	size_t cap;
	int have;
	char radio_id[32]; /* from CAT INFO when known */
};

void orx_image_init(struct orx_image *img);
void orx_image_clear(struct orx_image *img);
int orx_image_set(struct orx_image *img, const uint8_t *data, size_t size);
/* Take ownership of malloc'd buffer (no copy). */
int orx_image_adopt(struct orx_image *img, uint8_t *data, size_t size);
int orx_image_load_file(struct orx_image *img, const char *path);
int orx_image_save_file(const struct orx_image *img, const char *path);
int orx_image_make_empty(struct orx_image *img);

#endif
