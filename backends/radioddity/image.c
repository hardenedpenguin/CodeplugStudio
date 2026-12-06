#include "image.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Channel bank layout (must match codeplug.h). */
#define RD_CH_BANK_SIZE 0x1c10u
#define RD_CH_BANK0     0x003780u
#define RD_CH_BANK1     0x00b1b0u
#define RD_CH_NBANKS    8

void rd_image_init(struct rd_image *img)
{
	memset(img, 0, sizeof(*img));
	img->version = RD_IMAGE_VERSION;
	img->model = RD_MODEL_GD77;
	snprintf(img->model_name, sizeof(img->model_name), "GD-77");
}

void rd_image_free(struct rd_image *img)
{
	if (!img)
		return;
	free(img->seg0);
	free(img->seg1);
	memset(img, 0, sizeof(*img));
}

void rd_image_steal(struct rd_image *dst, struct rd_image *src)
{
	if (!dst || !src)
		return;
	rd_image_free(dst);
	*dst = *src;
	memset(src, 0, sizeof(*src));
}

enum rd_model rd_model_from_id(const char *id)
{
	if (id && strcmp(id, "BF-5R") == 0)
		return RD_MODEL_RD5R;
	return RD_MODEL_GD77;
}

void rd_model_set_name(struct rd_image *img, enum rd_model model)
{
	if (!img)
		return;
	img->model = model;
	snprintf(img->model_name, sizeof(img->model_name), "%s",
		 model == RD_MODEL_RD5R ? "RD-5R" : "GD-77");
}

const uint8_t *rd_image_ptr(const struct rd_image *img, uint32_t addr,
			    uint32_t need)
{
	if (!img || !img->have)
		return NULL;
	if (addr >= RD_SEG0_ADDR && addr + need <= RD_SEG0_ADDR + RD_SEG0_SIZE)
		return img->seg0 + (addr - RD_SEG0_ADDR);
	if (addr >= RD_SEG1_ADDR && addr + need <= RD_SEG1_ADDR + RD_SEG1_SIZE)
		return img->seg1 + (addr - RD_SEG1_ADDR);
	return NULL;
}

uint8_t *rd_image_ptr_mut(struct rd_image *img, uint32_t addr, uint32_t need)
{
	return (uint8_t *)rd_image_ptr(img, addr, need);
}

static void clear_channel_bitmaps(struct rd_image *img)
{
	/*
	 * Fresh alloc fills segments with 0xff. Channel bank occupancy uses
	 * set bits, so clear each bank's 16-byte bitmask to "all empty".
	 */
	for (unsigned b = 0; b < RD_CH_NBANKS; b++) {
		uint32_t addr = (b == 0) ? RD_CH_BANK0
					 : RD_CH_BANK1 + (b - 1) * RD_CH_BANK_SIZE;
		uint8_t *bank = rd_image_ptr_mut(img, addr, RD_CH_BANK_SIZE);
		if (bank)
			memset(bank, 0, 16);
	}
}

int rd_image_alloc(struct rd_image *img)
{
	int fresh0 = 0, fresh1 = 0;

	if (!img)
		return -1;
	if (!img->seg0) {
		img->seg0 = malloc(RD_SEG0_SIZE);
		if (!img->seg0)
			return -1;
		memset(img->seg0, 0xff, RD_SEG0_SIZE);
		fresh0 = 1;
	}
	if (!img->seg1) {
		img->seg1 = malloc(RD_SEG1_SIZE);
		if (!img->seg1)
			return -1;
		memset(img->seg1, 0xff, RD_SEG1_SIZE);
		fresh1 = 1;
	}
	img->have = 1;
	if (fresh0 || fresh1)
		clear_channel_bitmaps(img);
	return 0;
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

int rd_image_save(const struct rd_image *img, const char *path)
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

	/* Write via temp file so a failed export cannot truncate the original. */
	f = fopen(tmp_path, "wb");
	if (!f)
		return -1;
	if (fwrite(RD_IMAGE_MAGIC, 1, 4, f) != 4)
		goto fail;
	if (write_u32(f, img->version) != 0)
		goto fail;
	memset(model, 0, sizeof(model));
	memcpy(model, img->model_name, sizeof(model));
	model[sizeof(model) - 1] = '\0';
	if (fwrite(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	if (write_u32(f, RD_SEG0_ADDR) != 0 || write_u32(f, RD_SEG0_SIZE) != 0)
		goto fail;
	if (fwrite(img->seg0, 1, RD_SEG0_SIZE, f) != RD_SEG0_SIZE)
		goto fail;
	if (write_u32(f, RD_SEG1_ADDR) != 0 || write_u32(f, RD_SEG1_SIZE) != 0)
		goto fail;
	if (fwrite(img->seg1, 1, RD_SEG1_SIZE, f) != RD_SEG1_SIZE)
		goto fail;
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

int rd_image_load(struct rd_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	char model[32];
	uint32_t ver, a0, s0, a1, s1;
	struct rd_image tmp;

	if (!img || !path)
		return -1;

	/* Load into a temporary image so failures leave *img unchanged. */
	rd_image_init(&tmp);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, RD_IMAGE_MAGIC, 4) != 0)
		goto fail;
	if (read_u32(f, &ver) != 0 || ver != RD_IMAGE_VERSION)
		goto fail;
	if (fread(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	model[sizeof(model) - 1] = '\0';
	memcpy(tmp.model_name, model, sizeof(tmp.model_name));
	tmp.model_name[sizeof(tmp.model_name) - 1] = '\0';
	tmp.model = (strcmp(model, "RD-5R") == 0) ? RD_MODEL_RD5R : RD_MODEL_GD77;
	if (read_u32(f, &a0) != 0 || read_u32(f, &s0) != 0)
		goto fail;
	if (a0 != RD_SEG0_ADDR || s0 != RD_SEG0_SIZE)
		goto fail;
	if (rd_image_alloc(&tmp) != 0)
		goto fail;
	if (fread(tmp.seg0, 1, RD_SEG0_SIZE, f) != RD_SEG0_SIZE)
		goto fail;
	if (read_u32(f, &a1) != 0 || read_u32(f, &s1) != 0)
		goto fail;
	if (a1 != RD_SEG1_ADDR || s1 != RD_SEG1_SIZE)
		goto fail;
	if (fread(tmp.seg1, 1, RD_SEG1_SIZE, f) != RD_SEG1_SIZE)
		goto fail;
	fclose(f);
	rd_image_steal(img, &tmp);
	return 0;
fail:
	fclose(f);
	rd_image_free(&tmp);
	return -1;
}
