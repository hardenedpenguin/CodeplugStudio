#include "image.h"
#include "codeplug.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void orx_image_init(struct orx_image *img)
{
	memset(img, 0, sizeof(*img));
}

void orx_image_clear(struct orx_image *img)
{
	free(img->data);
	img->data = NULL;
	img->size = 0;
	img->cap = 0;
	img->have = 0;
	img->radio_id[0] = '\0';
}

int orx_image_set(struct orx_image *img, const uint8_t *data, size_t size)
{
	uint8_t *buf;

	if (!img || !data || size == 0)
		return -1;
	buf = malloc(size);
	if (!buf)
		return -1;
	memcpy(buf, data, size);
	free(img->data);
	img->data = buf;
	img->size = size;
	img->cap = size;
	img->have = 1;
	return 0;
}

int orx_image_adopt(struct orx_image *img, uint8_t *data, size_t size)
{
	if (!img || !data || size == 0)
		return -1;
	free(img->data);
	img->data = data;
	img->size = size;
	img->cap = size;
	img->have = 1;
	return 0;
}

int orx_image_load_file(struct orx_image *img, const char *path)
{
	FILE *f;
	long sz;
	uint8_t *buf;

	if (!img || !path)
		return -1;
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return -1;
	}
	sz = ftell(f);
	if (sz < (long)ORX_HDR_SIZE) {
		fclose(f);
		return -1;
	}
	rewind(f);
	buf = malloc((size_t)sz);
	if (!buf) {
		fclose(f);
		return -1;
	}
	if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
		free(buf);
		fclose(f);
		return -1;
	}
	fclose(f);
	free(img->data);
	img->data = buf;
	img->size = (size_t)sz;
	img->cap = (size_t)sz;
	img->have = 1;
	return 0;
}

int orx_image_save_file(const struct orx_image *img, const char *path)
{
	FILE *f;

	if (!img || !img->have || !img->data || !path)
		return -1;
	f = fopen(path, "wb");
	if (!f)
		return -1;
	if (fwrite(img->data, 1, img->size, f) != img->size) {
		fclose(f);
		return -1;
	}
	fclose(f);
	return 0;
}

int orx_image_make_empty(struct orx_image *img)
{
	uint8_t *buf;

	buf = calloc(1, ORX_HDR_SIZE);
	if (!buf)
		return -1;
	orx_put_u64_le(buf + 0, ORX_MAGIC);
	orx_put_u16_le(buf + 8, (0 << 8) | 1); /* v0.1 */
	orx_write_str(buf + 10, ORX_STR_SIZE, "Codeplug Studio");
	orx_write_str(buf + 42, ORX_STR_SIZE, "");
	orx_put_u64_le(buf + 74, (uint64_t)time(NULL));
	orx_put_u16_le(buf + 82, 0); /* ct_count */
	orx_put_u16_le(buf + 84, 0); /* ch_count */
	orx_put_u16_le(buf + 86, 0); /* b_count */
	free(img->data);
	img->data = buf;
	img->size = ORX_HDR_SIZE;
	img->cap = ORX_HDR_SIZE;
	img->have = 1;
	return 0;
}
