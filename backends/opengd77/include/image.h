#ifndef OPENGD77_IMAGE_H
#define OPENGD77_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#define OGD_IMAGE_MAGIC   "OGCP"
#define OGD_IMAGE_VERSION 1

/* Segment sizes are identical for OpenGD77 and OpenUV380 (qdmr). */
#define OGD_SEG0_SIZE 0x05fe0u
#define OGD_SEG1_SIZE 0x03b00u
#define OGD_SEG2_SIZE 0x011a0u
#define OGD_SEG3_SIZE 0x13e60u

#define OGD_CH_BANK_SIZE 0x1c10u
#define OGD_CH_SIZE      0x38u
#define OGD_CH_BANKS     8

enum ogd_layout {
	OGD_LAYOUT_GD77 = 0,  /* EEPROM + FLASH split */
	OGD_LAYOUT_UV380 = 1, /* all FLASH, remapped high banks */
};

enum ogd_mem {
	OGD_MEM_EEPROM = 0,
	OGD_MEM_FLASH = 1,
};

struct ogd_image {
	uint32_t version;
	enum ogd_layout layout;
	char model_name[32];
	uint32_t radio_type;
	uint8_t *seg0;
	uint8_t *seg1;
	uint8_t *seg2;
	uint8_t *seg3;
	int have;
};

void ogd_image_init(struct ogd_image *img);
void ogd_image_free(struct ogd_image *img);
void ogd_image_steal(struct ogd_image *dst, struct ogd_image *src);
int ogd_image_alloc(struct ogd_image *img);

/* Layout helpers */
enum ogd_layout ogd_layout_from_type(uint32_t radio_type);
int ogd_radio_type_supported(uint32_t radio_type);
void ogd_model_set_from_type(struct ogd_image *img, uint32_t radio_type);

uint32_t ogd_seg_addr(enum ogd_layout layout, int seg);
enum ogd_mem ogd_seg_mem(enum ogd_layout layout, int seg);
uint32_t ogd_seg_size(int seg);
uint8_t *ogd_seg_buf(struct ogd_image *img, int seg);
const uint8_t *ogd_seg_buf_c(const struct ogd_image *img, int seg);

const uint8_t *ogd_image_ptr(const struct ogd_image *img, enum ogd_mem mem,
			     uint32_t addr, uint32_t need);
uint8_t *ogd_image_ptr_mut(struct ogd_image *img, enum ogd_mem mem,
			   uint32_t addr, uint32_t need);

/* Channel bank absolute address + memory for this layout. */
void ogd_channel_bank_loc(enum ogd_layout layout, unsigned bank,
			  enum ogd_mem *mem, uint32_t *addr);

int ogd_image_save(const struct ogd_image *img, const char *path);
int ogd_image_load(struct ogd_image *img, const char *path);

#endif /* OPENGD77_IMAGE_H */
