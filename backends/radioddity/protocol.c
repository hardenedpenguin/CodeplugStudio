#define _DEFAULT_SOURCE

#include "protocol.h"

#include <stdio.h>
#include <string.h>

static const uint8_t CMD_PRG[] = { 0x02, 'P', 'R', 'O', 'G', 'R', 'A' };
static const uint8_t CMD_PRG2[] = { 'M', 0x02 };
static const uint8_t CMD_ACK = 'A';
static const uint8_t CMD_ENDR[] = { 'E', 'N', 'D', 'R' };
static const uint8_t CMD_ENDW[] = { 'E', 'N', 'D', 'W' };
static const uint8_t CMD_CWB0[] = { 'C', 'W', 'B', 0x04, 0, 0, 0, 0 };
static const uint8_t CMD_CWB1[] = { 'C', 'W', 'B', 0x04, 0, 1, 0, 0 };
static const uint8_t CMD_CWB3[] = { 'C', 'W', 'B', 0x04, 0, 3, 0, 0 };
static const uint8_t CMD_CWB4[] = { 'C', 'W', 'B', 0x04, 0, 4, 0, 0 };

int rd_enter_program(struct rd_dev *dev)
{
	uint8_t ack = 0;
	uint8_t reply[16];
	char *p;

	if (!dev || !dev->hid)
		return -1;
	if (dev->in_program)
		return 0;

	if (rd_hid_send_recv(dev->hid, CMD_PRG, 7, &ack, 1) != 0 || ack != CMD_ACK)
		return -1;
	if (rd_hid_send_recv(dev->hid, CMD_PRG2, 2, reply, 16) != 0)
		return -1;
	if (rd_hid_send_recv(dev->hid, &CMD_ACK, 1, &ack, 1) != 0 || ack != CMD_ACK)
		return -1;

	/* Reply e.g. "MD-760P" / "BF-5R" padded with 0xff. */
	p = memchr(reply, 0xff, sizeof(reply));
	if (p)
		*p = '\0';
	else
		reply[sizeof(reply) - 1] = '\0';
	snprintf(dev->model_id, sizeof(dev->model_id), "%s", (char *)reply);
	dev->current_bank = RD_BANK_NONE;
	dev->in_program = 1;
	return 0;
}

int rd_leave_program(struct rd_dev *dev, int writing)
{
	uint8_t ack = 0;
	const uint8_t *cmd = writing ? CMD_ENDW : CMD_ENDR;

	if (!dev || !dev->hid || !dev->in_program)
		return 0;
	if (rd_hid_send_recv(dev->hid, cmd, 4, &ack, 1) != 0 || ack != CMD_ACK)
		return -1;
	dev->in_program = 0;
	dev->current_bank = RD_BANK_NONE;
	return 0;
}

int rd_select_bank(struct rd_dev *dev, enum rd_bank bank)
{
	uint8_t ack = 0;
	const uint8_t *cmd;

	if (!dev || !dev->hid || !dev->in_program)
		return -1;
	if (bank != RD_BANK_LOWER && bank != RD_BANK_UPPER &&
	    bank != RD_BANK_CS_LOWER && bank != RD_BANK_CS_UPPER)
		return -1;
	if (dev->current_bank == bank)
		return 0;
	switch (bank) {
	case RD_BANK_UPPER:
		cmd = CMD_CWB1;
		break;
	case RD_BANK_CS_LOWER:
		cmd = CMD_CWB3;
		break;
	case RD_BANK_CS_UPPER:
		cmd = CMD_CWB4;
		break;
	default:
		cmd = CMD_CWB0;
		break;
	}
	if (rd_hid_send_recv(dev->hid, cmd, 8, &ack, 1) != 0 || ack != CMD_ACK) {
		/* Selection may have taken effect; do not trust the cache. */
		dev->current_bank = RD_BANK_NONE;
		return -1;
	}
	dev->current_bank = bank;
	return 0;
}

static enum rd_bank bank_for_addr(uint32_t addr)
{
	return (addr < 0x10000u) ? RD_BANK_LOWER : RD_BANK_UPPER;
}

int rd_read_blocks(struct rd_dev *dev, uint32_t addr, uint8_t *data, int nbytes)
{
	uint8_t cmd[4];
	uint8_t reply[36];

	if (!dev || !data || nbytes <= 0 || (nbytes % 32) != 0)
		return -1;

	for (int n = 0; n < nbytes; n += 32) {
		uint32_t block = addr + (uint32_t)n;

		if (rd_select_bank(dev, bank_for_addr(block)) != 0)
			return -1;
		cmd[0] = 'R';
		cmd[1] = (uint8_t)(block >> 8);
		cmd[2] = (uint8_t)block;
		cmd[3] = 32;
		if (rd_hid_send_recv(dev->hid, cmd, 4, reply, sizeof(reply)) != 0)
			return -1;
		/* Reject a stale/mismatched block reply. */
		if (reply[0] != 'R' || reply[1] != cmd[1] || reply[2] != cmd[2] ||
		    reply[3] != 32)
			return -1;
		memcpy(data + n, reply + 4, 32);
	}
	return 0;
}

int rd_write_blocks(struct rd_dev *dev, uint32_t addr, const uint8_t *data,
		    int nbytes)
{
	uint8_t cmd[4 + 32];
	uint8_t ack;
	int retries;

	if (!dev || !data || nbytes <= 0 || (nbytes % 32) != 0)
		return -1;

	for (int n = 0; n < nbytes; n += 32) {
		uint32_t block = addr + (uint32_t)n;

		if (rd_select_bank(dev, bank_for_addr(block)) != 0)
			return -1;
		retries = 0;
	retry:
		cmd[0] = 'W';
		cmd[1] = (uint8_t)(block >> 8);
		cmd[2] = (uint8_t)block;
		cmd[3] = 32;
		memcpy(cmd + 4, data + n, 32);
		if (rd_hid_send_recv(dev->hid, cmd, 36, &ack, 1) != 0)
			return -1;
		if (ack != CMD_ACK) {
			if (++retries > 10)
				return -1;
			goto retry;
		}
	}
	return 0;
}

int rd_write_bank(struct rd_dev *dev, enum rd_bank bank, uint32_t addr,
		  const uint8_t *data, int nbytes)
{
	uint8_t cmd[4 + 32];
	uint8_t ack;
	int retries;

	if (!dev || !data || nbytes <= 0 || (nbytes % 32) != 0)
		return -1;
	if (bank != RD_BANK_LOWER && bank != RD_BANK_UPPER &&
	    bank != RD_BANK_CS_LOWER && bank != RD_BANK_CS_UPPER)
		return -1;

	for (int n = 0; n < nbytes; n += 32) {
		uint32_t block = (addr + (uint32_t)n) & 0xffffu;

		if (rd_select_bank(dev, bank) != 0)
			return -1;
		retries = 0;
	retry:
		cmd[0] = 'W';
		cmd[1] = (uint8_t)(block >> 8);
		cmd[2] = (uint8_t)block;
		cmd[3] = 32;
		memcpy(cmd + 4, data + n, 32);
		if (rd_hid_send_recv(dev->hid, cmd, 36, &ack, 1) != 0)
			return -1;
		if (ack != CMD_ACK) {
			if (++retries > 10)
				return -1;
			goto retry;
		}
	}
	return 0;
}
