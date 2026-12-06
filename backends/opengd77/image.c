#include "image.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* OpenGD77 (EEPROM + FLASH) */
#define GD_SEG0_ADDR 0x00080u
#define GD_SEG1_ADDR 0x07500u
#define GD_SEG2_ADDR 0x00000u
#define GD_SEG3_ADDR 0x7b000u
#define GD_CH_BANK0  0x003780u
#define GD_CH_BANK1  0x07b1b0u

/* OpenUV380 (all FLASH) */
#define UV_SEG0_ADDR 0x00080u
#define UV_SEG1_ADDR 0x07500u
#define UV_SEG2_ADDR 0x20000u
#define UV_SEG3_ADDR 0x9b000u
#define UV_CH_BANK0  0x003780u
#define UV_CH_BANK1  0x09b1b0u

void ogd_image_init(struct ogd_image *img)
{
	memset(img, 0, sizeof(*img));
	img->version = OGD_IMAGE_VERSION;
	img->layout = OGD_LAYOUT_GD77;
	snprintf(img->model_name, sizeof(img->model_name), "OpenGD77");
}

void ogd_image_free(struct ogd_image *img)
{
	if (!img)
		return;
	free(img->seg0);
	free(img->seg1);
	free(img->seg2);
	free(img->seg3);
	memset(img, 0, sizeof(*img));
}

void ogd_image_steal(struct ogd_image *dst, struct ogd_image *src)
{
	if (!dst || !src)
		return;
	ogd_image_free(dst);
	*dst = *src;
	memset(src, 0, sizeof(*src));
}

enum ogd_layout ogd_layout_from_type(uint32_t radio_type)
{
	return (radio_type <= 4) ? OGD_LAYOUT_GD77 : OGD_LAYOUT_UV380;
}

int ogd_radio_type_supported(uint32_t radio_type)
{
	return radio_type <= 10;
}

void ogd_model_set_from_type(struct ogd_image *img, uint32_t radio_type)
{
	if (!img)
		return;
	img->radio_type = radio_type;
	img->layout = ogd_layout_from_type(radio_type);
	snprintf(img->model_name, sizeof(img->model_name), "%s",
		 ogd_radio_type_name(radio_type));
}

uint32_t ogd_seg_size(int seg)
{
	switch (seg) {
	case 0:
		return OGD_SEG0_SIZE;
	case 1:
		return OGD_SEG1_SIZE;
	case 2:
		return OGD_SEG2_SIZE;
	case 3:
		return OGD_SEG3_SIZE;
	default:
		return 0;
	}
}

uint32_t ogd_seg_addr(enum ogd_layout layout, int seg)
{
	if (layout == OGD_LAYOUT_UV380) {
		switch (seg) {
		case 0:
			return UV_SEG0_ADDR;
		case 1:
			return UV_SEG1_ADDR;
		case 2:
			return UV_SEG2_ADDR;
		case 3:
			return UV_SEG3_ADDR;
		default:
			return 0;
		}
	}
	switch (seg) {
	case 0:
		return GD_SEG0_ADDR;
	case 1:
		return GD_SEG1_ADDR;
	case 2:
		return GD_SEG2_ADDR;
	case 3:
		return GD_SEG3_ADDR;
	default:
		return 0;
	}
}

enum ogd_mem ogd_seg_mem(enum ogd_layout layout, int seg)
{
	if (layout == OGD_LAYOUT_UV380)
		return OGD_MEM_FLASH;
	return (seg <= 1) ? OGD_MEM_EEPROM : OGD_MEM_FLASH;
}

uint8_t *ogd_seg_buf(struct ogd_image *img, int seg)
{
	if (!img)
		return NULL;
	switch (seg) {
	case 0:
		return img->seg0;
	case 1:
		return img->seg1;
	case 2:
		return img->seg2;
	case 3:
		return img->seg3;
	default:
		return NULL;
	}
}

const uint8_t *ogd_seg_buf_c(const struct ogd_image *img, int seg)
{
	return ogd_seg_buf((struct ogd_image *)img, seg);
}

void ogd_channel_bank_loc(enum ogd_layout layout, unsigned bank,
			  enum ogd_mem *mem, uint32_t *addr)
{
	if (layout == OGD_LAYOUT_UV380) {
		*mem = OGD_MEM_FLASH;
		*addr = (bank == 0) ? UV_CH_BANK0
				    : UV_CH_BANK1 + (bank - 1) * OGD_CH_BANK_SIZE;
		return;
	}
	if (bank == 0) {
		*mem = OGD_MEM_EEPROM;
		*addr = GD_CH_BANK0;
	} else {
		*mem = OGD_MEM_FLASH;
		*addr = GD_CH_BANK1 + (bank - 1) * OGD_CH_BANK_SIZE;
	}
}

static void clear_channel_bitmaps(struct ogd_image *img)
{
	for (unsigned b = 0; b < OGD_CH_BANKS; b++) {
		enum ogd_mem mem;
		uint32_t addr;
		uint8_t *bank;

		ogd_channel_bank_loc(img->layout, b, &mem, &addr);
		bank = ogd_image_ptr_mut(img, mem, addr, OGD_CH_BANK_SIZE);
		if (bank)
			memset(bank, 0, 16);
	}
}

int ogd_image_alloc(struct ogd_image *img)
{
	int fresh = 0;
	uint8_t **bufs[4];
	uint32_t sizes[4] = { OGD_SEG0_SIZE, OGD_SEG1_SIZE, OGD_SEG2_SIZE,
			      OGD_SEG3_SIZE };

	if (!img)
		return -1;
	bufs[0] = &img->seg0;
	bufs[1] = &img->seg1;
	bufs[2] = &img->seg2;
	bufs[3] = &img->seg3;
	for (int i = 0; i < 4; i++) {
		if (!*bufs[i]) {
			*bufs[i] = malloc(sizes[i]);
			if (!*bufs[i])
				return -1;
			memset(*bufs[i], 0xff, sizes[i]);
			fresh = 1;
		}
	}
	img->have = 1;
	if (fresh)
		clear_channel_bitmaps(img);
	return 0;
}

const uint8_t *ogd_image_ptr(const struct ogd_image *img, enum ogd_mem mem,
			     uint32_t addr, uint32_t need)
{
	if (!img || !img->have)
		return NULL;
	for (int s = 0; s < 4; s++) {
		uint32_t base, size;
		const uint8_t *buf;

		if (ogd_seg_mem(img->layout, s) != mem)
			continue;
		base = ogd_seg_addr(img->layout, s);
		size = ogd_seg_size(s);
		buf = ogd_seg_buf_c(img, s);
		if (!buf)
			continue;
		if (addr >= base) {
			uint32_t off = addr - base;
			if (off <= size && need <= size - off)
				return buf + off;
		}
	}
	return NULL;
}

uint8_t *ogd_image_ptr_mut(struct ogd_image *img, enum ogd_mem mem,
			   uint32_t addr, uint32_t need)
{
	return (uint8_t *)ogd_image_ptr(img, mem, addr, need);
}

static int write_u32(FILE *f, uint32_t v)
{
	uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16),
			 (uint8_t)(v >> 24) };
	return fwrite(b, 1, 4, f) == 4 ? 0 : -1;
}

static int read_u32(FILE *f, uint32_t *v)
{
	uint8_t b[4];
	if (fread(b, 1, 4, f) != 4)
		return -1;
	*v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
	     ((uint32_t)b[3] << 24);
	return 0;
}

static int write_seg(FILE *f, uint32_t addr, uint32_t size, const uint8_t *data)
{
	if (write_u32(f, addr) != 0 || write_u32(f, size) != 0)
		return -1;
	return fwrite(data, 1, size, f) == size ? 0 : -1;
}

static int read_seg(FILE *f, uint32_t expect_addr, uint32_t expect_size,
		    uint8_t *data)
{
	uint32_t addr, size;
	if (read_u32(f, &addr) != 0 || read_u32(f, &size) != 0)
		return -1;
	if (addr != expect_addr || size != expect_size)
		return -1;
	return fread(data, 1, expect_size, f) == expect_size ? 0 : -1;
}

int ogd_image_save(const struct ogd_image *img, const char *path)
{
	FILE *f;
	char model[32];
	char tmp_path[4096];
	int n;

	if (!img || !img->have || !path)
		return -1;
	n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	if (n < 0 || (size_t)n >= sizeof(tmp_path))
		return -1;

	f = fopen(tmp_path, "wb");
	if (!f)
		return -1;
	if (fwrite(OGD_IMAGE_MAGIC, 1, 4, f) != 4)
		goto fail;
	if (write_u32(f, img->version) != 0)
		goto fail;
	memset(model, 0, sizeof(model));
	memcpy(model, img->model_name, sizeof(model));
	model[sizeof(model) - 1] = '\0';
	if (fwrite(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	if (write_u32(f, img->radio_type) != 0)
		goto fail;
	for (int s = 0; s < 4; s++) {
		if (write_seg(f, ogd_seg_addr(img->layout, s), ogd_seg_size(s),
			      ogd_seg_buf_c(img, s)) != 0)
			goto fail;
	}
	if (fclose(f) != 0) {
		f = NULL;
		goto fail;
	}
	f = NULL;
	if (rename(tmp_path, path) != 0) {
		unlink(tmp_path);
		return -1;
	}
	return 0;
fail:
	if (f)
		fclose(f);
	unlink(tmp_path);
	return -1;
}

static enum ogd_layout layout_from_seg0_addr(uint32_t radio_type, uint32_t a0)
{
	enum ogd_layout from_type = ogd_layout_from_type(radio_type);
	(void)a0;
	/*
	 * Segment 0 address is 0x80 for both layouts. Prefer radio_type;
	 * fall back is unnecessary for v1 files that always store type.
	 */
	return from_type;
}

int ogd_image_load(struct ogd_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	char model[32];
	uint32_t ver, radio_type;
	struct ogd_image tmp;

	if (!img || !path)
		return -1;

	ogd_image_init(&tmp);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, OGD_IMAGE_MAGIC, 4) != 0)
		goto fail;
	if (read_u32(f, &ver) != 0 || ver != OGD_IMAGE_VERSION)
		goto fail;
	if (fread(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	model[sizeof(model) - 1] = '\0';
	memcpy(tmp.model_name, model, sizeof(tmp.model_name));
	tmp.model_name[sizeof(tmp.model_name) - 1] = '\0';
	if (read_u32(f, &radio_type) != 0)
		goto fail;
	tmp.radio_type = radio_type;
	tmp.layout = layout_from_seg0_addr(radio_type, 0);
	if (ogd_image_alloc(&tmp) != 0)
		goto fail;
	for (int s = 0; s < 4; s++) {
		if (read_seg(f, ogd_seg_addr(tmp.layout, s), ogd_seg_size(s),
			     ogd_seg_buf(&tmp, s)) != 0)
			goto fail;
	}
	fclose(f);
	ogd_image_steal(img, &tmp);
	return 0;
fail:
	fclose(f);
	ogd_image_free(&tmp);
	return -1;
}
