#ifndef DM32UV_PROTOCOL_H
#define DM32UV_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define DM_VID 0x067bu
#define DM_PID 0x23a3u
#define DM_BLOCK 0x1000u
#define DM_TIMEOUT_MS 5000
#define DM_READ_TIMEOUT_MS 15000

/* Virtual codeplug window used by qdmr (inclusive-exclusive). */
#define DM_VIRT_LO 0x00003000u
#define DM_VIRT_HI 0x00068000u
#define DM_MAX_MAP 256

struct dm_map_entry {
	uint32_t phys;
	uint32_t virt;
};

struct dm_addr_map {
	struct dm_map_entry e[DM_MAX_MAP];
	int n;
};

struct dm_dev {
	int fd;
	int state; /* 0 closed, 1 open, 2 sysinfo, 3 program */
	char model_id[16];
	char fw_version[32];
	uint32_t cp_lo;
	uint32_t cp_hi;
	uint32_t cs_lo;
	uint32_t cs_hi;
};

int dm_probe(char *dev_out, size_t dev_out_sz);
int dm_open(struct dm_dev *dev, const char *path);
void dm_close(struct dm_dev *dev);

int dm_identify(struct dm_dev *dev);
int dm_enter_program(struct dm_dev *dev);
int dm_build_addr_map(struct dm_dev *dev, struct dm_addr_map *map,
		      void (*progress)(unsigned pct, void *ud), void *ud);

int dm_read(struct dm_dev *dev, uint32_t addr, uint8_t *data, int nbytes);
int dm_write_block(struct dm_dev *dev, uint32_t addr, const uint8_t *data);

uint32_t dm_map_to_phys(const struct dm_addr_map *map, uint32_t virt);
uint32_t dm_map_to_virt(const struct dm_addr_map *map, uint32_t phys);

#endif /* DM32UV_PROTOCOL_H */
