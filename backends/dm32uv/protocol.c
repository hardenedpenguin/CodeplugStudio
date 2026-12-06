#define _DEFAULT_SOURCE

#include "protocol.h"

#include "cps_serial.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum {
	DM_ST_CLOSED = 0,
	DM_ST_OPEN = 1,
	DM_ST_SYSINFO = 2,
	DM_ST_PROGRAM = 3,
};

static int send_bytes(struct dm_dev *dev, const void *buf, size_t n)
{
	return cps_serial_write_all(dev->fd, buf, n);
}

static int recv_bytes(struct dm_dev *dev, void *buf, size_t n, int timeout_ms)
{
	return cps_serial_read_exact(dev->fd, buf, n, timeout_ms);
}

static int msleep(int ms)
{
	return usleep((useconds_t)ms * 1000u);
}

uint32_t dm_map_to_phys(const struct dm_addr_map *map, uint32_t virt)
{
	uint32_t pref = virt >> 12;
	if (!map)
		return UINT32_MAX;
	for (int i = 0; i < map->n; i++) {
		if ((map->e[i].virt >> 12) == pref)
			return (map->e[i].phys & ~0xfffu) | (virt & 0xfffu);
	}
	return UINT32_MAX;
}

uint32_t dm_map_to_virt(const struct dm_addr_map *map, uint32_t phys)
{
	uint32_t pref = phys >> 12;
	if (!map)
		return UINT32_MAX;
	for (int i = 0; i < map->n; i++) {
		if ((map->e[i].phys >> 12) == pref)
			return (map->e[i].virt & ~0xfffu) | (phys & 0xfffu);
	}
	return UINT32_MAX;
}

int dm_probe(char *dev_out, size_t dev_out_sz)
{
	static const struct cps_usb_id ids[] = { { DM_VID, DM_PID } };
	char *found[8];
	int n;

	n = cps_serial_detect(found, 8, ids, 1);
	if (n <= 0)
		return -1;
	if (dev_out && dev_out_sz)
		snprintf(dev_out, dev_out_sz, "%s", found[0]);
	for (int i = 0; i < n; i++)
		free(found[i]);
	return 0;
}

int dm_open(struct dm_dev *dev, const char *path)
{
	if (!dev || !path)
		return -1;
	memset(dev, 0, sizeof(*dev));
	dev->fd = -1;
	dev->fd = cps_serial_open(path, 115200);
	if (dev->fd < 0)
		return -1;
	(void)cps_serial_set_dtr(dev->fd, 1);
	/* Settle + flush — radio needs quiet time before PSEARCH. */
	msleep(400);
	cps_serial_flush(dev->fd);
	msleep(400);
	dev->state = DM_ST_OPEN;
	return 0;
}

void dm_close(struct dm_dev *dev)
{
	if (!dev)
		return;
	if (dev->fd >= 0) {
		if (dev->state >= DM_ST_SYSINFO) {
			(void)cps_serial_set_dtr(dev->fd, 0);
			msleep(500);
		}
		cps_serial_close(dev->fd);
		dev->fd = -1;
	}
	dev->state = DM_ST_CLOSED;
}

static int psearch(struct dm_dev *dev)
{
	static const char req[] = { 'P', 'S', 'E', 'A', 'R', 'C', 'H' };
	uint8_t resp[8];

	cps_serial_flush(dev->fd);
	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, resp, 1, DM_TIMEOUT_MS) != 0)
		return -1;
	if (resp[0] != 0x06)
		return -1;
	if (recv_bytes(dev, resp + 1, 7, DM_TIMEOUT_MS) != 0)
		return -1;
	memcpy(dev->model_id, resp + 1, 7);
	dev->model_id[7] = '\0';
	return 0;
}

static int passsta(struct dm_dev *dev)
{
	static const char req[] = { 'P', 'A', 'S', 'S', 'S', 'T', 'A' };
	uint8_t resp[3];

	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, resp, 3, DM_TIMEOUT_MS) != 0)
		return -1;
	return resp[0] == 0x50 ? 0 : -1;
}

static int sysinfo(struct dm_dev *dev)
{
	static const char req[] = { 'S', 'Y', 'S', 'I', 'N', 'F', 'O' };
	uint8_t resp = 0;

	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, &resp, 1, DM_TIMEOUT_MS) != 0)
		return -1;
	return resp == 0x06 ? 0 : -1;
}

static int value_query(struct dm_dev *dev, uint8_t id, uint8_t *payload,
		       uint8_t *len_out)
{
	uint8_t req[5] = { 'V', 0, 0, 0, id };
	uint8_t hdr[3];

	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, hdr, 3, DM_TIMEOUT_MS) != 0)
		return -1;
	if (hdr[0] != 'V' || hdr[1] != id)
		return -1;
	*len_out = hdr[2];
	if (*len_out > 0 &&
	    recv_bytes(dev, payload, *len_out, DM_TIMEOUT_MS) != 0)
		return -1;
	return 0;
}

int dm_identify(struct dm_dev *dev)
{
	uint8_t payload[255];
	uint8_t len = 0;
	int ok = 0;

	if (!dev || dev->fd < 0)
		return -1;
	if (dev->state >= DM_ST_SYSINFO)
		return 0;

	for (int attempt = 0; attempt < 3; attempt++) {
		msleep(500);
		cps_serial_flush(dev->fd);
		if (psearch(dev) == 0) {
			ok = 1;
			break;
		}
	}
	if (!ok)
		return -1;

	/* Accept DP570UV / DM32 / DM-32 family identifiers. */
	if (strstr(dev->model_id, "DP570") == NULL &&
	    strstr(dev->model_id, "DM32") == NULL &&
	    strstr(dev->model_id, "DM-32") == NULL)
		return -1;

	msleep(100);
	if (passsta(dev) != 0)
		return -1;
	msleep(100);
	if (sysinfo(dev) != 0)
		return -1;

	msleep(100);
	if (value_query(dev, 0x01, payload, &len) != 0)
		return -1;
	if (len >= sizeof(dev->fw_version))
		len = sizeof(dev->fw_version) - 1;
	memcpy(dev->fw_version, payload, len);
	dev->fw_version[len] = '\0';

	msleep(100);
	if (value_query(dev, 0x0a, payload, &len) != 0 || len < 8)
		return -1;
	dev->cp_lo = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
		     ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
	dev->cp_hi = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
		     ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);

	msleep(100);
	if (value_query(dev, 0x0f, payload, &len) != 0 || len < 8)
		return -1;
	dev->cs_lo = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
		     ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
	dev->cs_hi = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
		     ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);

	dev->state = DM_ST_SYSINFO;
	return 0;
}

int dm_enter_program(struct dm_dev *dev)
{
	static const uint8_t prog[] = { 0xff, 0xff, 0xff, 0xff, 0x0c,
					'P',  'R',  'O',  'G',  'R',
					'A',  'M' };
	uint8_t ukn = 0x02;
	uint8_t ping = 0x06;
	uint8_t resp = 0;
	uint8_t ukn_resp[8];

	if (!dev || dev->fd < 0)
		return -1;
	if (dev->state == DM_ST_PROGRAM)
		return 0;
	if (dev->state < DM_ST_SYSINFO && dm_identify(dev) != 0)
		return -1;

	if (send_bytes(dev, prog, sizeof(prog)) != 0)
		return -1;
	if (recv_bytes(dev, &resp, 1, DM_TIMEOUT_MS) != 0 || resp != 0x06)
		return -1;

	if (send_bytes(dev, &ukn, 1) != 0)
		return -1;
	if (recv_bytes(dev, ukn_resp, sizeof(ukn_resp), DM_TIMEOUT_MS) != 0)
		return -1;

	if (send_bytes(dev, &ping, 1) != 0)
		return -1;
	if (recv_bytes(dev, &resp, 1, DM_TIMEOUT_MS) != 0 || resp != 0x06)
		return -1;

	dev->state = DM_ST_PROGRAM;
	return 0;
}

int dm_read(struct dm_dev *dev, uint32_t addr, uint8_t *data, int nbytes)
{
	uint8_t req[6];
	uint8_t hdr[6];
	uint16_t got;

	if (!dev || !data || nbytes <= 0 || nbytes > (int)DM_BLOCK)
		return -1;

	req[0] = 'R';
	req[1] = (uint8_t)(addr & 0xff);
	req[2] = (uint8_t)((addr >> 8) & 0xff);
	req[3] = (uint8_t)((addr >> 16) & 0xff);
	req[4] = (uint8_t)(nbytes & 0xff);
	req[5] = (uint8_t)((nbytes >> 8) & 0xff);

	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, hdr, 6, DM_TIMEOUT_MS) != 0)
		return -1;
	if (hdr[0] != 'W')
		return -1;
	got = (uint16_t)hdr[4] | ((uint16_t)hdr[5] << 8);
	if (got == 0 || got > (uint16_t)nbytes)
		return -1;
	if (recv_bytes(dev, data, got,
		       nbytes >= 1024 ? DM_READ_TIMEOUT_MS : DM_TIMEOUT_MS) != 0)
		return -1;
	if (got < (uint16_t)nbytes)
		memset(data + got, 0, (size_t)nbytes - got);
	return 0;
}

int dm_write_block(struct dm_dev *dev, uint32_t addr, const uint8_t *data)
{
	uint8_t req[6 + DM_BLOCK];
	uint8_t ack = 0;

	if (!dev || !data)
		return -1;

	req[0] = 'W';
	req[1] = (uint8_t)(addr & 0xff);
	req[2] = (uint8_t)((addr >> 8) & 0xff);
	req[3] = (uint8_t)((addr >> 16) & 0xff);
	req[4] = 0x00;
	req[5] = 0x10; /* 4096 LE */
	memcpy(req + 6, data, DM_BLOCK);

	if (send_bytes(dev, req, sizeof(req)) != 0)
		return -1;
	if (recv_bytes(dev, &ack, 1, DM_TIMEOUT_MS) != 0)
		return -1;
	return ack == 0x06 ? 0 : -1;
}

int dm_build_addr_map(struct dm_dev *dev, struct dm_addr_map *map,
		      void (*progress)(unsigned pct, void *ud), void *ud)
{
	uint32_t lo, hi, span;

	if (!dev || !map)
		return -1;
	if (dm_enter_program(dev) != 0)
		return -1;

	memset(map, 0, sizeof(*map));
	lo = dev->cp_lo & ~0xfffu;
	hi = dev->cp_hi;
	span = (hi > lo) ? (hi - lo) : 1;

	for (uint32_t addr = lo; addr < hi; addr += DM_BLOCK) {
		uint8_t prefix = 0;
		uint32_t virt;

		msleep(20);
		if (dm_read(dev, addr + 0xfffu, &prefix, 1) != 0)
			return -1;
		if (prefix == 0x00 || prefix == 0xff)
			continue;
		virt = ((uint32_t)prefix) << 12;
		if (map->n >= DM_MAX_MAP)
			return -1;
		map->e[map->n].phys = addr;
		map->e[map->n].virt = virt;
		map->n++;
		if (progress)
			progress((unsigned)(((addr - lo) * 100u) / span), ud);
	}
	if (progress)
		progress(100, ud);
	return 0;
}
