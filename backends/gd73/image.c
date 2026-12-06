#include "image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void gd73_image_init(struct gd73_image *img)
{
	memset(img, 0, sizeof(*img));
	img->version = GD73_IMAGE_VERSION;
	snprintf(img->model_name, sizeof(img->model_name), "GD-73");
}

void gd73_image_free(struct gd73_image *img)
{
	if (!img)
		return;
	free(img->data);
	memset(img, 0, sizeof(*img));
}

void gd73_image_steal(struct gd73_image *dst, struct gd73_image *src)
{
	if (!dst || !src)
		return;
	gd73_image_free(dst);
	*dst = *src;
	memset(src, 0, sizeof(*src));
}

int gd73_image_alloc(struct gd73_image *img)
{
	if (!img)
		return -1;
	if (img->data)
		return 0;
	img->data = calloc(1, GD73_IMAGE_SIZE);
	if (!img->data)
		return -1;
	return 0;
}

const uint8_t *gd73_image_ptr(const struct gd73_image *img, uint32_t addr,
			      uint32_t need)
{
	if (!img || !img->have || !img->data || need == 0)
		return NULL;
	if ((uint64_t)addr + need > GD73_IMAGE_SIZE)
		return NULL;
	return img->data + addr;
}

uint8_t *gd73_image_ptr_mut(struct gd73_image *img, uint32_t addr, uint32_t need)
{
	return (uint8_t *)gd73_image_ptr(img, addr, need);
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

int gd73_image_save(const struct gd73_image *img, const char *path)
{
	FILE *f;
	char tmp_path[4096];
	char model[32];
	int n;

	if (!img || !img->have || !img->data || !path)
		return -1;
	n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	if (n < 0 || (size_t)n >= sizeof(tmp_path))
		return -1;

	f = fopen(tmp_path, "wb");
	if (!f)
		return -1;
	if (fwrite(GD73_IMAGE_MAGIC, 1, 4, f) != 4)
		goto fail;
	if (write_u32(f, img->version) != 0)
		goto fail;
	memset(model, 0, sizeof(model));
	memcpy(model, img->model_name, sizeof(model));
	model[sizeof(model) - 1] = '\0';
	if (fwrite(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	if (fwrite(img->data, 1, GD73_IMAGE_SIZE, f) != GD73_IMAGE_SIZE)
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

int gd73_image_load(struct gd73_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	char model[32];
	uint32_t ver;
	struct gd73_image tmp;

	if (!img || !path)
		return -1;

	gd73_image_init(&tmp);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, GD73_IMAGE_MAGIC, 4) != 0)
		goto fail;
	if (read_u32(f, &ver) != 0 || ver != GD73_IMAGE_VERSION)
		goto fail;
	if (fread(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	model[sizeof(model) - 1] = '\0';
	memcpy(tmp.model_name, model, sizeof(tmp.model_name));
	if (gd73_image_alloc(&tmp) != 0)
		goto fail;
	if (fread(tmp.data, 1, GD73_IMAGE_SIZE, f) != GD73_IMAGE_SIZE)
		goto fail;
	tmp.have = 1;
	fclose(f);
	gd73_image_steal(img, &tmp);
	return 0;
fail:
	fclose(f);
	gd73_image_free(&tmp);
	return -1;
}
