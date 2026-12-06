#ifndef ORX_BACKUP_H
#define ORX_BACKUP_H

#include "protocol.h"

#include <stddef.h>
#include <stdint.h>

#define ORX_MAX_MEMS 8
#define ORXCP_MAGIC 0x4d58524fu /* "ORXM" LE */
#define ORXCP_VERSION 1
#define ORXCP_HDR_SIZE 64

struct orx_mem_blob {
	struct orx_meminfo info;
	uint8_t *data;
	size_t size;
};

struct orx_backup {
	char radio_id[32];
	size_t nmem;
	struct orx_mem_blob mems[ORX_MAX_MEMS];
	int have;
};

void orx_backup_init(struct orx_backup *b);
void orx_backup_clear(struct orx_backup *b);
int orx_backup_set_mem(struct orx_backup *b, size_t index, const struct orx_meminfo *info,
		       const uint8_t *data, size_t size);
int orx_backup_load_file(struct orx_backup *b, const char *path);
int orx_backup_save_file(const struct orx_backup *b, const char *path);
/* Find first memory blob that looks like an OBCF .rtxc (magic RTXC). */
int orx_backup_find_rtxc(const struct orx_backup *b, const uint8_t **data_out,
			 size_t *size_out);

#endif
