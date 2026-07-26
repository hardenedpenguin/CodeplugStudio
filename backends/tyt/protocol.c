#define _DEFAULT_SOURCE

#include "protocol.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int md380_command(struct tyt_dfu *d, uint8_t a, uint8_t b)
{
	uint8_t cmd[2] = { a, b };

	if (tyt_dfu_download(d, 0, cmd, 2) != 0)
		return -1;
	usleep(100000);
	return tyt_dfu_wait_idle(d);
}

static int set_address(struct tyt_dfu *d, uint32_t address)
{
	uint8_t cmd[5] = {
		0x21,
		(uint8_t)address,
		(uint8_t)(address >> 8),
		(uint8_t)(address >> 16),
		(uint8_t)(address >> 24),
	};

	if (tyt_dfu_download(d, 0, cmd, 5) != 0)
		return -1;
	return tyt_dfu_wait_idle(d);
}

static int erase_block(struct tyt_dfu *d, uint32_t address)
{
	uint8_t cmd[5] = {
		0x41,
		(uint8_t)address,
		(uint8_t)(address >> 8),
		(uint8_t)(address >> 16),
		(uint8_t)(address >> 24),
	};

	if (tyt_dfu_download(d, 0, cmd, 5) != 0)
		return -1;
	return tyt_dfu_wait_idle(d);
}

int tyt_enter_program(struct tyt_dfu *d)
{
	if (tyt_dfu_wait_idle(d) != 0)
		return -1;
	if (md380_command(d, 0x91, 0x01) != 0)
		return -1;
	if (set_address(d, 0) != 0)
		return -1;
	return 0;
}

int tyt_identify(struct tyt_dfu *d, char *id_out, size_t id_out_sz)
{
	uint8_t data[64];

	if (!id_out || id_out_sz < 2)
		return -1;
	if (md380_command(d, 0xa2, 0x01) != 0)
		return -1;
	memset(data, 0, sizeof(data));
	if (tyt_dfu_upload(d, 0, data, sizeof(data)) != 0)
		return -1;
	data[sizeof(data) - 1] = '\0';
	snprintf(id_out, id_out_sz, "%s", (const char *)data);
	return id_out[0] ? 0 : -1;
}

int tyt_reboot(struct tyt_dfu *d)
{
	uint8_t cmd[2] = { 0x91, 0x05 };

	if (tyt_dfu_wait_idle(d) != 0)
		return -1;
	return tyt_dfu_download(d, 0, cmd, 2) == 0 ? 0 : -1;
}

int tyt_mem_read(struct tyt_dfu *d, uint32_t addr, uint8_t *buf, size_t len)
{
	if (!buf || (addr % TYT_BLOCK) != 0 || (len % TYT_BLOCK) != 0)
		return -1;
	for (size_t off = 0; off < len; off += TYT_BLOCK) {
		uint32_t a = addr + (uint32_t)off;
		uint32_t block = a / TYT_BLOCK;
		if (tyt_dfu_upload(d, block + 2, buf + off, TYT_BLOCK) != 0) {
			fprintf(stderr, "tyt: read failed at 0x%08x\n", a);
			return -1;
		}
	}
	return 0;
}

int tyt_mem_write(struct tyt_dfu *d, uint32_t addr, const uint8_t *buf, size_t len)
{
	if (!buf || (addr % TYT_BLOCK) != 0 || (len % TYT_BLOCK) != 0)
		return -1;
	for (size_t off = 0; off < len; off += TYT_BLOCK) {
		uint32_t a = addr + (uint32_t)off;
		uint32_t block = a / TYT_BLOCK;
		uint8_t tmp[TYT_BLOCK];
		memcpy(tmp, buf + off, TYT_BLOCK);
		if (tyt_dfu_download(d, block + 2, tmp, TYT_BLOCK) != 0) {
			fprintf(stderr, "tyt: write failed at 0x%08x\n", a);
			return -1;
		}
		if (tyt_dfu_wait_idle(d) != 0)
			return -1;
	}
	return 0;
}

int tyt_mem_erase(struct tyt_dfu *d, uint32_t addr, size_t len)
{
	uint32_t start = addr & ~0xffffu;
	uint32_t end = (addr + (uint32_t)len + 0xffffu) & ~0xffffu;

	if (md380_command(d, 0x91, 0x01) != 0)
		return -1;
	usleep(100000);
	for (uint32_t a = start; a < end; a += 0x10000u) {
		if (erase_block(d, a) != 0)
			return -1;
	}
	return set_address(d, 0);
}
