#ifndef TYT_IMAGE_H
#define TYT_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define TYT_IMAGE_MAGIC   "TYCP"
#define TYT_IMAGE_VERSION 1

/* UV380 / UV390 / MD-2017 / DM-1701 family memory map (qdmr). */
#define TYT_SEG0_ADDR 0x002000u
#define TYT_SEG0_SIZE 0x03e000u
#define TYT_SEG1_ADDR 0x110000u
#define TYT_SEG1_SIZE 0x090000u

#define TYT_ADDR_CHANNELS  0x110000u
#define TYT_CHANNEL_SIZE   0x40u
#define TYT_NUM_CHANNELS   3000

#define TYT_ADDR_CONTACTS  0x140000u
#define TYT_CONTACT_SIZE   0x24u
#define TYT_NUM_CONTACTS   10000

#define TYT_ADDR_ZONES     0x0149e0u
#define TYT_ZONE_SIZE      0x40u
#define TYT_NUM_ZONES      250

#define TYT_ADDR_ZONEEXTS  0x031000u
#define TYT_ZONEEXT_SIZE   0xe0u

struct tyt_image {
	uint32_t version;
	char model[16];
	uint8_t *seg0; /* TYT_SEG0_SIZE @ TYT_SEG0_ADDR */
	uint8_t *seg1; /* TYT_SEG1_SIZE @ TYT_SEG1_ADDR */
	int have;
};

void tyt_image_init(struct tyt_image *img);
void tyt_image_free(struct tyt_image *img);
int tyt_image_alloc(struct tyt_image *img);

const uint8_t *tyt_image_ptr(const struct tyt_image *img, uint32_t addr, uint32_t need);
uint8_t *tyt_image_ptr_mut(struct tyt_image *img, uint32_t addr, uint32_t need);

int tyt_image_save(const struct tyt_image *img, const char *path);
int tyt_image_load(struct tyt_image *img, const char *path);

#endif /* TYT_IMAGE_H */
