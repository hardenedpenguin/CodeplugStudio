#define _DEFAULT_SOURCE
#define _GNU_SOURCE

#include "protocol.h"
#include "util.h"

#include "cps_serial.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define OGD_TIMEOUT_MS 5000

enum {
	OGD_READ_FLASH = 1,
	OGD_READ_EEPROM = 2,
	OGD_READ_FW_INFO = 9,
};

enum {
	OGD_SET_FLASH_SECTOR = 1,
	OGD_WRITE_SECTOR_BUFFER = 2,
	OGD_WRITE_FLASH_SECTOR = 3,
	OGD_WRITE_EEPROM = 4,
};

enum {
	OGD_CMD_SHOW_CPS = 0,
	OGD_CMD_CLEAR = 1,
	OGD_CMD_DISPLAY = 2,
	OGD_CMD_RENDER = 3,
	OGD_CMD_CLOSE = 5,
	OGD_CMD_CONTROL = 6,
};

enum {
	OGD_OPT_SAVE_SETTINGS_VFOS = 2,
	OGD_OPT_FLASH_GREEN = 3,
	OGD_OPT_FLASH_RED = 4,
	OGD_OPT_REBOOT = 1,
};

static char write_type(const struct ogd_dev *dev)
{
	return (dev && dev->variant == OGD_VARIANT_UV380) ? 'X' : 'W';
}

static int xfer_cmd(struct ogd_dev *dev, const void *req, size_t req_len)
{
	uint8_t resp = 0;

	if (!dev || dev->fd < 0)
		return -1;
	if (cps_serial_write_all(dev->fd, req, req_len) != 0)
		return -1;
	if (cps_serial_read_exact(dev->fd, &resp, 1, OGD_TIMEOUT_MS) != 0)
		return -1;
	/* Command ACK is ASCII '-' */
	return resp == '-' ? 0 : -1;
}

static int send_simple_cmd(struct ogd_dev *dev, uint8_t command, uint8_t option)
{
	uint8_t req[23];

	memset(req, 0, sizeof(req));
	req[0] = 'C';
	req[1] = command;
	req[2] = option;
	return xfer_cmd(dev, req, sizeof(req));
}

static int send_display(struct ogd_dev *dev, uint8_t x, uint8_t y,
			const char *msg, uint8_t n)
{
	uint8_t req[23];

	memset(req, 0, sizeof(req));
	req[0] = 'C';
	req[1] = OGD_CMD_DISPLAY;
	req[2] = x;
	req[3] = y;
	req[4] = 3; /* font */
	req[5] = 0; /* left align */
	req[6] = 0; /* not inverted */
	if (msg && n) {
		if (n > 16)
			n = 16;
		memcpy(req + 7, msg, n);
	}
	return xfer_cmd(dev, req, sizeof(req));
}

static int read_payload(struct ogd_dev *dev, uint8_t expect_type,
			uint8_t *payload, uint16_t expect_len)
{
	uint8_t hdr[3];
	uint16_t len;

	if (cps_serial_read_exact(dev->fd, hdr, 3, OGD_TIMEOUT_MS) != 0)
		return -1;
	if (hdr[0] != expect_type)
		return -1;
	len = ogd_u16_be(hdr + 1);
	if (len != expect_len)
		return -1;
	if (len > 0 &&
	    cps_serial_read_exact(dev->fd, payload, len, OGD_TIMEOUT_MS) != 0)
		return -1;
	return 0;
}

static int write_ack(struct ogd_dev *dev, char type, uint8_t command)
{
	uint8_t resp[2];

	if (cps_serial_read_exact(dev->fd, resp, 2, OGD_TIMEOUT_MS) != 0)
		return -1;
	return (resp[0] == (uint8_t)type && resp[1] == command) ? 0 : -1;
}

const char *ogd_radio_type_name(uint32_t type)
{
	switch (type) {
	case 0:
		return "GD-77";
	case 1:
		return "GD-77S";
	case 2:
		return "DM-1801";
	case 3:
		return "RD-5R";
	case 4:
		return "DM-1801A";
	case 5:
		return "MD-9600";
	case 6:
		return "MD-UV380";
	case 7:
		return "MD-380";
	case 8:
		return "DM-1701";
	case 9:
		return "MD-2017";
	case 10:
		return "DM-1701 RGB";
	default:
		return "OpenGD77";
	}
}

static void apply_variant(struct ogd_dev *dev)
{
	switch (dev->info.radio_type) {
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
		dev->variant = OGD_VARIANT_GD77;
		break;
	default:
		dev->variant = OGD_VARIANT_UV380;
		break;
	}
}

int ogd_usb_is_radiofoundry(const char *dev_path)
{
	char product[128];
	char mfr[128];

	if (!dev_path)
		return 0;
	if (cps_serial_usb_product(dev_path, product, sizeof(product)) == 0 &&
	    strcasestr(product, "RadioFoundry"))
		return 1;
	if (cps_serial_usb_manufacturer(dev_path, mfr, sizeof(mfr)) == 0 &&
	    strcasestr(mfr, "RadioFoundry"))
		return 1;
	return 0;
}

int ogd_probe_ex(char *dev_out, size_t dev_out_sz, int want_radiofoundry)
{
	static const struct cps_usb_id ids[] = { { OGD_VID, OGD_PID } };
	char *found[8];
	int n;
	int picked = -1;

	n = cps_serial_detect(found, 8, ids, 1);
	if (n <= 0)
		return -1;
	for (int i = 0; i < n; i++) {
		int is_rf = ogd_usb_is_radiofoundry(found[i]);
		if ((want_radiofoundry && is_rf) || (!want_radiofoundry && !is_rf)) {
			picked = i;
			break;
		}
	}
	if (picked < 0) {
		for (int i = 0; i < n; i++)
			free(found[i]);
		return -1;
	}
	if (dev_out && dev_out_sz)
		snprintf(dev_out, dev_out_sz, "%s", found[picked]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

int ogd_probe(char *dev_out, size_t dev_out_sz)
{
	return ogd_probe_ex(dev_out, dev_out_sz, 0);
}

int ogd_open(struct ogd_dev *dev, const char *path)
{
	if (!dev || !path)
		return -1;
	memset(dev, 0, sizeof(*dev));
	dev->fd = -1;
	dev->flash_sector = -1;
	dev->fd = cps_serial_open(path, 115200);
	if (dev->fd < 0)
		return -1;
	cps_serial_flush(dev->fd);
	return 0;
}

void ogd_close(struct ogd_dev *dev)
{
	if (!dev)
		return;
	if (dev->fd >= 0) {
		cps_serial_close(dev->fd);
		dev->fd = -1;
	}
	dev->flash_sector = -1;
	dev->have_info = 0;
}

int ogd_read_fw_info(struct ogd_dev *dev)
{
	uint8_t req[8];
	uint8_t payload[64];
	uint16_t want = (uint16_t)sizeof(struct ogd_fw_info);

	if (!dev || dev->fd < 0)
		return -1;

	/* Wire size is 46; never trust C sizeof if packing is wrong. */
	want = 46;
	if (want > sizeof(payload))
		return -1;

	memset(req, 0, sizeof(req));
	req[0] = 'R';
	req[1] = OGD_READ_FW_INFO;
	ogd_put_u16_be(req + 6, want);

	if (cps_serial_write_all(dev->fd, req, sizeof(req)) != 0)
		return -1;
	if (read_payload(dev, 'R', payload, want) != 0)
		return -1;

	/* FirmwareInfo fields are little-endian on the wire (qdmr). */
	memset(&dev->info, 0, sizeof(dev->info));
	dev->info.struct_version = ogd_u32_le(payload + 0);
	dev->info.radio_type = ogd_u32_le(payload + 4);
	memcpy(dev->info.fw_revision, payload + 8, 16);
	memcpy(dev->info.build_date, payload + 24, 16);
	dev->info.flash_serial = ogd_u32_le(payload + 40);
	dev->info.features = ogd_u16_le(payload + 44);
	dev->info.fw_revision[sizeof(dev->info.fw_revision) - 1] = '\0';
	dev->info.build_date[sizeof(dev->info.build_date) - 1] = '\0';
	apply_variant(dev);
	dev->have_info = 1;
	return 0;
}

int ogd_cps_begin_read(struct ogd_dev *dev)
{
	if (send_simple_cmd(dev, OGD_CMD_SHOW_CPS, 0) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CLEAR, 0) != 0)
		return -1;
	if (send_display(dev, 0, 0, "CPS", 3) != 0)
		return -1;
	if (send_display(dev, 0, 16, "Reading", 7) != 0)
		return -1;
	if (send_display(dev, 0, 32, "Codeplug", 8) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_RENDER, 0) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CONTROL, OGD_OPT_FLASH_GREEN) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CONTROL, OGD_OPT_SAVE_SETTINGS_VFOS) != 0)
		return -1;
	return 0;
}

int ogd_cps_begin_write(struct ogd_dev *dev)
{
	if (send_simple_cmd(dev, OGD_CMD_SHOW_CPS, 0) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CLEAR, 0) != 0)
		return -1;
	if (send_display(dev, 0, 0, "CPS", 3) != 0)
		return -1;
	if (send_display(dev, 0, 16, "Writing", 7) != 0)
		return -1;
	if (send_display(dev, 0, 32, "Codeplug", 8) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_RENDER, 0) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CONTROL, OGD_OPT_FLASH_RED) != 0)
		return -1;
	if (send_simple_cmd(dev, OGD_CMD_CONTROL, OGD_OPT_SAVE_SETTINGS_VFOS) != 0)
		return -1;
	dev->flash_sector = -1;
	return 0;
}

int ogd_cps_end(struct ogd_dev *dev)
{
	if (ogd_flash_finish(dev) != 0)
		return -1;
	return send_simple_cmd(dev, OGD_CMD_CLOSE, 0);
}

int ogd_reboot(struct ogd_dev *dev)
{
	return send_simple_cmd(dev, OGD_CMD_CONTROL, OGD_OPT_REBOOT);
}

int ogd_save_reboot(struct ogd_dev *dev)
{
	/* Option 0: save settings and reboot (open-firmware CPS). */
	return send_simple_cmd(dev, OGD_CMD_CONTROL, 0);
}

static int read_one(struct ogd_dev *dev, uint8_t command, uint32_t addr,
		    uint8_t *data)
{
	uint8_t req[8];

	memset(req, 0, sizeof(req));
	req[0] = 'R';
	req[1] = command;
	ogd_put_u32_be(req + 2, addr);
	ogd_put_u16_be(req + 6, OGD_BLOCK);
	if (cps_serial_write_all(dev->fd, req, sizeof(req)) != 0)
		return -1;
	return read_payload(dev, 'R', data, OGD_BLOCK);
}

int ogd_read_blocks(struct ogd_dev *dev, enum ogd_bank bank, uint32_t addr,
		    uint8_t *data, int nbytes)
{
	uint8_t cmd = (bank == OGD_EEPROM) ? OGD_READ_EEPROM : OGD_READ_FLASH;

	if (!dev || !data || nbytes <= 0 || (nbytes % OGD_BLOCK) != 0)
		return -1;
	for (int n = 0; n < nbytes; n += OGD_BLOCK) {
		if (read_one(dev, cmd, addr + (uint32_t)n, data + n) != 0)
			return -1;
	}
	return 0;
}

static int set_flash_sector(struct ogd_dev *dev, uint32_t addr)
{
	uint32_t sec = addr / OGD_SECTOR;
	uint8_t req[5];
	char type = write_type(dev);

	req[0] = (uint8_t)type;
	req[1] = OGD_SET_FLASH_SECTOR;
	req[2] = (uint8_t)((sec >> 16) & 0xff);
	req[3] = (uint8_t)((sec >> 8) & 0xff);
	req[4] = (uint8_t)(sec & 0xff);
	if (cps_serial_write_all(dev->fd, req, sizeof(req)) != 0)
		return -1;
	if (write_ack(dev, type, OGD_SET_FLASH_SECTOR) != 0)
		return -1;
	dev->flash_sector = (int)sec;
	return 0;
}

int ogd_flash_finish(struct ogd_dev *dev)
{
	uint8_t req[2];
	char type;

	if (!dev || dev->flash_sector < 0)
		return 0;
	type = write_type(dev);
	req[0] = (uint8_t)type;
	req[1] = OGD_WRITE_FLASH_SECTOR;
	if (cps_serial_write_all(dev->fd, req, sizeof(req)) != 0)
		return -1;
	if (write_ack(dev, type, OGD_WRITE_FLASH_SECTOR) != 0)
		return -1;
	dev->flash_sector = -1;
	return 0;
}

static int write_eeprom_one(struct ogd_dev *dev, uint32_t addr,
			    const uint8_t *data)
{
	uint8_t req[8 + OGD_BLOCK];
	char type = write_type(dev);

	req[0] = (uint8_t)type;
	req[1] = OGD_WRITE_EEPROM;
	ogd_put_u32_be(req + 2, addr);
	ogd_put_u16_be(req + 6, OGD_BLOCK);
	memcpy(req + 8, data, OGD_BLOCK);
	if (cps_serial_write_all(dev->fd, req, 8 + OGD_BLOCK) != 0)
		return -1;
	return write_ack(dev, type, OGD_WRITE_EEPROM);
}

static int write_flash_one(struct ogd_dev *dev, uint32_t addr,
			   const uint8_t *data)
{
	uint8_t req[8 + OGD_BLOCK];
	char type = write_type(dev);
	int sector = (int)(addr / OGD_SECTOR);

	if (dev->flash_sector >= 0 && dev->flash_sector != sector) {
		if (ogd_flash_finish(dev) != 0)
			return -1;
	}
	if (dev->flash_sector < 0) {
		if (set_flash_sector(dev, addr) != 0)
			return -1;
	}

	req[0] = (uint8_t)type;
	req[1] = OGD_WRITE_SECTOR_BUFFER;
	ogd_put_u32_be(req + 2, addr);
	ogd_put_u16_be(req + 6, OGD_BLOCK);
	memcpy(req + 8, data, OGD_BLOCK);
	if (cps_serial_write_all(dev->fd, req, 8 + OGD_BLOCK) != 0)
		return -1;
	return write_ack(dev, type, OGD_WRITE_SECTOR_BUFFER);
}

int ogd_write_blocks(struct ogd_dev *dev, enum ogd_bank bank, uint32_t addr,
		     const uint8_t *data, int nbytes)
{
	if (!dev || !data || nbytes <= 0 || (nbytes % OGD_BLOCK) != 0)
		return -1;

	if (bank == OGD_EEPROM) {
		if (ogd_flash_finish(dev) != 0)
			return -1;
		for (int n = 0; n < nbytes; n += OGD_BLOCK) {
			if (write_eeprom_one(dev, addr + (uint32_t)n,
					     data + n) != 0)
				return -1;
		}
		return 0;
	}

	for (int n = 0; n < nbytes; n += OGD_BLOCK) {
		if (write_flash_one(dev, addr + (uint32_t)n, data + n) != 0)
			return -1;
	}
	return 0;
}
