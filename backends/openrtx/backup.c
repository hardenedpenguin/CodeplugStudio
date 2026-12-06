#include "backup.h"
#include "codeplug.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void orx_backup_init(struct orx_backup *b)
{
	memset(b, 0, sizeof(*b));
}

void orx_backup_clear(struct orx_backup *b)
{
	if (!b)
		return;
	for (size_t i = 0; i < ORX_MAX_MEMS; i++) {
		free(b->mems[i].data);
		b->mems[i].data = NULL;
		b->mems[i].size = 0;
		memset(&b->mems[i].info, 0, sizeof(b->mems[i].info));
	}
	b->nmem = 0;
	b->have = 0;
	b->radio_id[0] = '\0';
}

int orx_backup_set_mem(struct orx_backup *b, size_t index, const struct orx_meminfo *info,
		       const uint8_t *data, size_t size)
{
	uint8_t *copy;

	if (!b || !info || !data || size == 0 || index >= ORX_MAX_MEMS)
		return -1;
	copy = malloc(size);
	if (!copy)
		return -1;
	memcpy(copy, data, size);
	free(b->mems[index].data);
	b->mems[index].data = copy;
	b->mems[index].size = size;
	b->mems[index].info = *info;
	b->mems[index].info.size = (uint32_t)size;
	if (index + 1 > b->nmem)
		b->nmem = index + 1;
	b->have = 1;
	return 0;
}

int orx_backup_load_file(struct orx_backup *b, const char *path)
{
	FILE *f;
	uint8_t hdr[ORXCP_HDR_SIZE];
	uint16_t ver, nmem;

	if (!b || !path)
		return -1;
	orx_backup_clear(b);
	f = fopen(path, "rb");
	if (!f)
		return -1;
	if (fread(hdr, 1, ORXCP_HDR_SIZE, f) != ORXCP_HDR_SIZE) {
		fclose(f);
		return -1;
	}
	if (orx_u32_le(hdr) != ORXCP_MAGIC) {
		fclose(f);
		return -1;
	}
	ver = orx_u16_le(hdr + 4);
	nmem = orx_u16_le(hdr + 6);
	if (ver != ORXCP_VERSION || nmem == 0 || nmem > ORX_MAX_MEMS) {
		fclose(f);
		return -1;
	}
	orx_read_str(hdr + 8, 32, b->radio_id, sizeof(b->radio_id));
	for (uint16_t i = 0; i < nmem; i++) {
		uint8_t mi[32];
		struct orx_meminfo info;
		uint8_t *data;
		uint32_t size;

		if (fread(mi, 1, 32, f) != 32) {
			orx_backup_clear(b);
			fclose(f);
			return -1;
		}
		info.size = orx_u32_le(mi);
		info.flags = mi[4];
		orx_read_str(mi + 5, 27, info.name, sizeof(info.name));
		size = info.size;
		if (size == 0 || size > 32u * 1024u * 1024u) {
			orx_backup_clear(b);
			fclose(f);
			return -1;
		}
		data = malloc(size);
		if (!data) {
			orx_backup_clear(b);
			fclose(f);
			return -1;
		}
		if (fread(data, 1, size, f) != size) {
			free(data);
			orx_backup_clear(b);
			fclose(f);
			return -1;
		}
		if (orx_backup_set_mem(b, i, &info, data, size) != 0) {
			free(data);
			orx_backup_clear(b);
			fclose(f);
			return -1;
		}
		free(data);
	}
	fclose(f);
	b->have = 1;
	return 0;
}

int orx_backup_save_file(const struct orx_backup *b, const char *path)
{
	FILE *f;
	uint8_t hdr[ORXCP_HDR_SIZE];

	if (!b || !b->have || !path || b->nmem == 0)
		return -1;
	f = fopen(path, "wb");
	if (!f)
		return -1;
	memset(hdr, 0, sizeof(hdr));
	orx_put_u32_le(hdr, ORXCP_MAGIC);
	orx_put_u16_le(hdr + 4, ORXCP_VERSION);
	orx_put_u16_le(hdr + 6, (uint16_t)b->nmem);
	orx_write_str(hdr + 8, 32, b->radio_id);
	if (fwrite(hdr, 1, ORXCP_HDR_SIZE, f) != ORXCP_HDR_SIZE) {
		fclose(f);
		return -1;
	}
	for (size_t i = 0; i < b->nmem; i++) {
		uint8_t mi[32];
		memset(mi, 0, sizeof(mi));
		orx_put_u32_le(mi, (uint32_t)b->mems[i].size);
		mi[4] = b->mems[i].info.flags;
		orx_write_str(mi + 5, 27, b->mems[i].info.name);
		if (fwrite(mi, 1, 32, f) != 32 ||
		    fwrite(b->mems[i].data, 1, b->mems[i].size, f) != b->mems[i].size) {
			fclose(f);
			return -1;
		}
	}
	fclose(f);
	return 0;
}

int orx_backup_find_rtxc(const struct orx_backup *b, const uint8_t **data_out,
			 size_t *size_out)
{
	if (!b || !b->have || !data_out || !size_out)
		return -1;
	for (size_t i = 0; i < b->nmem; i++) {
		if (b->mems[i].size >= ORX_HDR_SIZE && b->mems[i].data &&
		    orx_u64_le(b->mems[i].data) == ORX_MAGIC) {
			*data_out = b->mems[i].data;
			*size_out = b->mems[i].size;
			return 0;
		}
	}
	return -1;
}
