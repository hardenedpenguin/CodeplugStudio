#include "image.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tyt_image_init(struct tyt_image *img)
{
	memset(img, 0, sizeof(*img));
	img->version = TYT_IMAGE_VERSION;
	img->family = TYT_FAMILY_UV380;
}

void tyt_image_free(struct tyt_image *img)
{
	if (!img)
		return;
	free(img->seg0);
	free(img->seg1);
	memset(img, 0, sizeof(*img));
}

void tyt_image_set_family(struct tyt_image *img, enum tyt_family family)
{
	if (!img)
		return;
	img->family = family;
}

uint32_t tyt_addr_channels(const struct tyt_image *img)
{
	return (img && img->family == TYT_FAMILY_MD380) ? TYT_MD_ADDR_CHANNELS
							: TYT_UV_ADDR_CHANNELS;
}

int tyt_num_channels(const struct tyt_image *img)
{
	return (img && img->family == TYT_FAMILY_MD380) ? TYT_MD_NUM_CHANNELS
							: TYT_UV_NUM_CHANNELS;
}

uint32_t tyt_addr_contacts(const struct tyt_image *img)
{
	return (img && img->family == TYT_FAMILY_MD380) ? TYT_MD_ADDR_CONTACTS
							: TYT_UV_ADDR_CONTACTS;
}

int tyt_num_contacts(const struct tyt_image *img)
{
	return (img && img->family == TYT_FAMILY_MD380) ? TYT_MD_NUM_CONTACTS
							: TYT_UV_NUM_CONTACTS;
}

int tyt_has_zoneext(const struct tyt_image *img)
{
	return img && img->family == TYT_FAMILY_UV380;
}

int tyt_image_alloc(struct tyt_image *img)
{
	if (!img)
		return -1;
	if (!img->seg0) {
		img->seg0 = malloc(TYT_SEG0_SIZE);
		if (!img->seg0)
			return -1;
		memset(img->seg0, 0xff, TYT_SEG0_SIZE);
	}
	if (img->family == TYT_FAMILY_UV380 && !img->seg1) {
		img->seg1 = malloc(TYT_SEG1_SIZE);
		if (!img->seg1)
			return -1;
		memset(img->seg1, 0xff, TYT_SEG1_SIZE);
	}
	img->have = 1;
	return 0;
}

const uint8_t *tyt_image_ptr(const struct tyt_image *img, uint32_t addr, uint32_t need)
{
	if (!img || !img->have)
		return NULL;
	if (addr >= TYT_SEG0_ADDR && addr + need <= TYT_SEG0_ADDR + TYT_SEG0_SIZE)
		return img->seg0 + (addr - TYT_SEG0_ADDR);
	if (img->family == TYT_FAMILY_UV380 && img->seg1 && addr >= TYT_SEG1_ADDR &&
	    addr + need <= TYT_SEG1_ADDR + TYT_SEG1_SIZE)
		return img->seg1 + (addr - TYT_SEG1_ADDR);
	return NULL;
}

uint8_t *tyt_image_ptr_mut(struct tyt_image *img, uint32_t addr, uint32_t need)
{
	return (uint8_t *)tyt_image_ptr(img, addr, need);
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

int tyt_image_save(const struct tyt_image *img, const char *path)
{
	FILE *f;

	if (!img || !img->have || !path)
		return -1;
	f = fopen(path, "wb");
	if (!f)
		return -1;
	if (fwrite(TYT_IMAGE_MAGIC, 1, 4, f) != 4)
		goto fail;
	if (write_u32(f, TYT_IMAGE_VERSION) != 0)
		goto fail;
	if (fwrite(img->model, 1, 16, f) != 16)
		goto fail;
	if (write_u32(f, (uint32_t)img->family) != 0)
		goto fail;
	if (write_u32(f, TYT_SEG0_ADDR) != 0 || write_u32(f, TYT_SEG0_SIZE) != 0)
		goto fail;
	if (fwrite(img->seg0, 1, TYT_SEG0_SIZE, f) != TYT_SEG0_SIZE)
		goto fail;
	if (img->family == TYT_FAMILY_UV380) {
		if (!img->seg1)
			goto fail;
		if (write_u32(f, TYT_SEG1_ADDR) != 0 || write_u32(f, TYT_SEG1_SIZE) != 0)
			goto fail;
		if (fwrite(img->seg1, 1, TYT_SEG1_SIZE, f) != TYT_SEG1_SIZE)
			goto fail;
	} else {
		if (write_u32(f, 0) != 0 || write_u32(f, 0) != 0)
			goto fail;
	}
	fclose(f);
	return 0;
fail:
	fclose(f);
	return -1;
}

int tyt_image_load(struct tyt_image *img, const char *path)
{
	FILE *f;
	char magic[4];
	uint32_t ver, addr, size, family;

	if (!img || !path)
		return -1;
	tyt_image_free(img);
	tyt_image_init(img);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, TYT_IMAGE_MAGIC, 4) != 0)
		goto fail;
	if (read_u32(f, &ver) != 0)
		goto fail;
	img->version = ver;
	if (fread(img->model, 1, 16, f) != 16)
		goto fail;
	if (ver >= 2) {
		if (read_u32(f, &family) != 0)
			goto fail;
		img->family = (family == TYT_FAMILY_MD380) ? TYT_FAMILY_MD380
							   : TYT_FAMILY_UV380;
	} else {
		img->family = TYT_FAMILY_UV380;
	}
	if (tyt_image_alloc(img) != 0)
		goto fail;
	if (read_u32(f, &addr) != 0 || read_u32(f, &size) != 0)
		goto fail;
	if (addr != TYT_SEG0_ADDR || size != TYT_SEG0_SIZE)
		goto fail;
	if (fread(img->seg0, 1, TYT_SEG0_SIZE, f) != TYT_SEG0_SIZE)
		goto fail;
	if (read_u32(f, &addr) != 0 || read_u32(f, &size) != 0)
		goto fail;
	if (img->family == TYT_FAMILY_UV380) {
		if (addr != TYT_SEG1_ADDR || size != TYT_SEG1_SIZE)
			goto fail;
		if (fread(img->seg1, 1, TYT_SEG1_SIZE, f) != TYT_SEG1_SIZE)
			goto fail;
	} else if (addr != 0 || size != 0) {
		goto fail;
	}
	fclose(f);
	return 0;
fail:
	fclose(f);
	tyt_image_free(img);
	return -1;
}

int tyt_image_load_rdt(struct tyt_image *img, const char *path)
{
	FILE *f;
	long sz;

	if (!img || !path)
		return -1;
	tyt_image_free(img);
	tyt_image_init(img);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) != 0)
		goto fail;
	sz = ftell(f);
	if (sz == (long)TYT_RDT_UV_SIZE)
		img->family = TYT_FAMILY_UV380;
	else if (sz == (long)TYT_RDT_MD_SIZE)
		img->family = TYT_FAMILY_MD380;
	else
		goto fail;
	if (tyt_image_alloc(img) != 0)
		goto fail;
	if (fseek(f, (long)TYT_RDT_SEG0_FILE, SEEK_SET) != 0)
		goto fail;
	if (fread(img->seg0, 1, TYT_SEG0_SIZE, f) != TYT_SEG0_SIZE)
		goto fail;
	if (img->family == TYT_FAMILY_UV380) {
		if (fseek(f, (long)TYT_RDT_SEG1_FILE, SEEK_SET) != 0)
			goto fail;
		if (fread(img->seg1, 1, TYT_SEG1_SIZE, f) != TYT_SEG1_SIZE)
			goto fail;
		snprintf(img->model, sizeof(img->model), "MD-UV380");
	} else {
		snprintf(img->model, sizeof(img->model), "MD-380");
	}
	fclose(f);
	return 0;
fail:
	fclose(f);
	tyt_image_free(img);
	return -1;
}

int tyt_image_save_rdt(const struct tyt_image *img, const char *path)
{
	FILE *f;
	uint8_t *buf;
	size_t rdt_sz;
	const char *label;

	if (!img || !img->have || !path)
		return -1;
	if (img->family == TYT_FAMILY_MD380) {
		rdt_sz = TYT_RDT_MD_SIZE;
		label = "MD-380";
	} else {
		if (!img->seg1)
			return -1;
		rdt_sz = TYT_RDT_UV_SIZE;
		label = "MD-UV380";
	}
	buf = calloc(1, rdt_sz);
	if (!buf)
		return -1;
	memcpy(buf + 0x125, label, strlen(label));
	memcpy(buf + TYT_RDT_SEG0_FILE, img->seg0, TYT_SEG0_SIZE);
	if (img->family == TYT_FAMILY_UV380)
		memcpy(buf + TYT_RDT_SEG1_FILE, img->seg1, TYT_SEG1_SIZE);
	f = fopen(path, "wb");
	if (!f) {
		free(buf);
		return -1;
	}
	if (fwrite(buf, 1, rdt_sz, f) != rdt_sz) {
		fclose(f);
		free(buf);
		return -1;
	}
	fclose(f);
	free(buf);
	return 0;
}
