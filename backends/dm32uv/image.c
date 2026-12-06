#include "image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void dm_image_init(struct dm_image *img)
{
	memset(img, 0, sizeof(*img));
	img->version = DM_IMAGE_VERSION;
	snprintf(img->model_name, sizeof(img->model_name), "DM-32UV");
}

void dm_image_free(struct dm_image *img)
{
	if (!img)
		return;
	memset(img, 0, sizeof(*img));
}

void dm_image_steal(struct dm_image *dst, struct dm_image *src)
{
	if (!dst || !src)
		return;
	*dst = *src;
	memset(src, 0, sizeof(*src));
}

static int find_block(const struct dm_image *img, uint32_t virt)
{
	uint32_t base = virt & ~0xfffu;
	for (int i = 0; i < img->n_blocks; i++) {
		if (img->blocks[i].virt == base)
			return i;
	}
	return -1;
}

const uint8_t *dm_image_block(const struct dm_image *img, uint32_t virt)
{
	int i;
	if (!img || !img->have)
		return NULL;
	i = find_block(img, virt);
	return i >= 0 ? img->blocks[i].data : NULL;
}

uint8_t *dm_image_block_mut(struct dm_image *img, uint32_t virt)
{
	return (uint8_t *)dm_image_block(img, virt);
}

int dm_image_ensure_block(struct dm_image *img, uint32_t virt)
{
	uint32_t base = virt & ~0xfffu;
	int i;

	if (!img)
		return -1;
	i = find_block(img, base);
	if (i >= 0)
		return 0;
	if (img->n_blocks >= DM_MAX_BLOCKS)
		return -1;
	i = img->n_blocks++;
	img->blocks[i].virt = base;
	img->blocks[i].phys = 0;
	memset(img->blocks[i].data, 0, DM_BLOCK);
	img->have = 1;
	return 0;
}

const uint8_t *dm_image_ptr(const struct dm_image *img, uint32_t addr,
			    uint32_t need)
{
	const uint8_t *blk;
	uint32_t off;

	if (!img || need == 0)
		return NULL;
	/* Must not cross a block boundary. */
	if ((addr & ~0xfffu) != ((addr + need - 1) & ~0xfffu))
		return NULL;
	blk = dm_image_block(img, addr);
	if (!blk)
		return NULL;
	off = addr & 0xfffu;
	return blk + off;
}

uint8_t *dm_image_ptr_mut(struct dm_image *img, uint32_t addr, uint32_t need)
{
	return (uint8_t *)dm_image_ptr(img, addr, need);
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

int dm_image_save(const struct dm_image *img, const char *path)
{
	FILE *f;
	char tmp_path[4096];
	char model[32], fw[32];
	int n;

	if (!img || !img->have || !path)
		return -1;
	n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	if (n < 0 || (size_t)n >= sizeof(tmp_path))
		return -1;

	f = fopen(tmp_path, "wb");
	if (!f)
		return -1;
	if (fwrite(DM_IMAGE_MAGIC, 1, 4, f) != 4)
		goto fail;
	if (write_u32(f, img->version) != 0)
		goto fail;
	memset(model, 0, sizeof(model));
	memcpy(model, img->model_name, sizeof(model));
	model[sizeof(model) - 1] = '\0';
	if (fwrite(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	memset(fw, 0, sizeof(fw));
	memcpy(fw, img->fw_version, sizeof(fw));
	fw[sizeof(fw) - 1] = '\0';
	if (fwrite(fw, 1, sizeof(fw), f) != sizeof(fw))
		goto fail;
	if (write_u32(f, img->cp_lo) != 0 || write_u32(f, img->cp_hi) != 0)
		goto fail;
	if (write_u32(f, (uint32_t)img->n_blocks) != 0)
		goto fail;
	for (int i = 0; i < img->n_blocks; i++) {
		if (write_u32(f, img->blocks[i].virt) != 0)
			goto fail;
		if (write_u32(f, img->blocks[i].phys) != 0)
			goto fail;
		if (fwrite(img->blocks[i].data, 1, DM_BLOCK, f) != DM_BLOCK)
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

int dm_image_load(struct dm_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	char model[32], fw[32];
	uint32_t ver, nblocks;
	struct dm_image tmp;

	if (!img || !path)
		return -1;

	dm_image_init(&tmp);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, DM_IMAGE_MAGIC, 4) != 0)
		goto fail;
	if (read_u32(f, &ver) != 0 || ver != DM_IMAGE_VERSION)
		goto fail;
	if (fread(model, 1, sizeof(model), f) != sizeof(model))
		goto fail;
	model[sizeof(model) - 1] = '\0';
	memcpy(tmp.model_name, model, sizeof(tmp.model_name));
	if (fread(fw, 1, sizeof(fw), f) != sizeof(fw))
		goto fail;
	fw[sizeof(fw) - 1] = '\0';
	memcpy(tmp.fw_version, fw, sizeof(tmp.fw_version));
	if (read_u32(f, &tmp.cp_lo) != 0 || read_u32(f, &tmp.cp_hi) != 0)
		goto fail;
	if (read_u32(f, &nblocks) != 0 || nblocks > DM_MAX_BLOCKS)
		goto fail;
	for (uint32_t i = 0; i < nblocks; i++) {
		if (read_u32(f, &tmp.blocks[i].virt) != 0)
			goto fail;
		if (read_u32(f, &tmp.blocks[i].phys) != 0)
			goto fail;
		if (fread(tmp.blocks[i].data, 1, DM_BLOCK, f) != DM_BLOCK)
			goto fail;
	}
	tmp.n_blocks = (int)nblocks;
	tmp.have = 1;
	fclose(f);
	dm_image_steal(img, &tmp);
	return 0;
fail:
	fclose(f);
	dm_image_free(&tmp);
	return -1;
}
