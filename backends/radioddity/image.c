#include "image.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

int rd_image_alloc(struct rd_image *img)
{
	if (!img)
		return -1;
	if (!img->seg0) {
		img->seg0 = malloc(RD_SEG0_SIZE);
		if (!img->seg0)
			return -1;
		memset(img->seg0, 0xff, RD_SEG0_SIZE);
	}
	if (!img->seg1) {
		img->seg1 = malloc(RD_SEG1_SIZE);
		if (!img->seg1)
			return -1;
		memset(img->seg1, 0xff, RD_SEG1_SIZE);
	}
	img->have = 1;
	return 0;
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

	if (!img || !img->have || !path)
		return -1;
	f = fopen(path, "wb");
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
	fclose(f);
	return 0;
fail:
	fclose(f);
	return -1;
}

int rd_image_load(struct rd_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	char model[32];
	uint32_t ver, a0, s0, a1, s1;

	if (!img || !path)
		return -1;
	rd_image_free(img);
	rd_image_init(img);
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
	memcpy(img->model_name, model, sizeof(img->model_name));
	img->model_name[sizeof(img->model_name) - 1] = '\0';
	img->model = (strcmp(model, "RD-5R") == 0) ? RD_MODEL_RD5R : RD_MODEL_GD77;
	if (read_u32(f, &a0) != 0 || read_u32(f, &s0) != 0)
		goto fail;
	if (a0 != RD_SEG0_ADDR || s0 != RD_SEG0_SIZE)
		goto fail;
	if (rd_image_alloc(img) != 0)
		goto fail;
	if (fread(img->seg0, 1, RD_SEG0_SIZE, f) != RD_SEG0_SIZE)
		goto fail;
	if (read_u32(f, &a1) != 0 || read_u32(f, &s1) != 0)
		goto fail;
	if (a1 != RD_SEG1_ADDR || s1 != RD_SEG1_SIZE)
		goto fail;
	if (fread(img->seg1, 1, RD_SEG1_SIZE, f) != RD_SEG1_SIZE)
		goto fail;
	fclose(f);
	return 0;
fail:
	fclose(f);
	rd_image_free(img);
	return -1;
}
