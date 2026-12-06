#ifndef OPENGD77_PROTOCOL_H
#define OPENGD77_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define OGD_VID   0x1fc9u
#define OGD_PID   0x0094u
#define OGD_BLOCK 32
#define OGD_SECTOR 4096

enum ogd_bank {
	OGD_EEPROM = 0,
	OGD_FLASH = 1,
};

enum ogd_variant {
	OGD_VARIANT_GD77 = 0, /* write type 'W' */
	OGD_VARIANT_UV380 = 1, /* write type 'X' */
};

struct ogd_fw_info {
	uint32_t struct_version;
	uint32_t radio_type;
	char fw_revision[16];
	char build_date[16];
	uint32_t flash_serial;
	uint16_t features;
};

struct ogd_dev {
	int fd;
	enum ogd_variant variant;
	struct ogd_fw_info info;
	int have_info;
	int flash_sector; /* -1 if none selected */
};

int ogd_probe(char *dev_out, size_t dev_out_sz);
int ogd_open(struct ogd_dev *dev, const char *path);
void ogd_close(struct ogd_dev *dev);

int ogd_read_fw_info(struct ogd_dev *dev);
int ogd_cps_begin_read(struct ogd_dev *dev);
int ogd_cps_begin_write(struct ogd_dev *dev);
int ogd_cps_end(struct ogd_dev *dev);
int ogd_reboot(struct ogd_dev *dev);

int ogd_read_blocks(struct ogd_dev *dev, enum ogd_bank bank, uint32_t addr,
		    uint8_t *data, int nbytes);
int ogd_write_blocks(struct ogd_dev *dev, enum ogd_bank bank, uint32_t addr,
		     const uint8_t *data, int nbytes);
int ogd_flash_finish(struct ogd_dev *dev);

const char *ogd_radio_type_name(uint32_t type);

#endif /* OPENGD77_PROTOCOL_H */
