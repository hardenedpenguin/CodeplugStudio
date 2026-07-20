#include "protocol.h"

#include "cps_serial.h"

#include <string.h>

uint8_t nf_checksum(const uint8_t *data, size_t len)
{
	unsigned sum = 0;
	for (size_t i = 0; i < len; i++)
		sum += data[i];
	return (uint8_t)(sum & 0xff);
}

static int nf_expect_ack(int fd, uint8_t expected)
{
	uint8_t ack = 0;
	if (cps_serial_read_exact(fd, &ack, 1, CPS_SERIAL_DEFAULT_MS) != 0)
		return -1;
	return ack == expected ? 0 : -1;
}

int nf_ping(int fd)
{
	uint8_t cmd = NF_CMD_PING;
	if (cps_serial_write_all(fd, &cmd, 1) != 0)
		return -1;
	return nf_expect_ack(fd, NF_CMD_PING);
}

int nf_radio_disable(int fd)
{
	uint8_t cmd = NF_CMD_DISABLE_RADIO;
	if (cps_serial_write_all(fd, &cmd, 1) != 0)
		return -1;
	return nf_expect_ack(fd, NF_CMD_DISABLE_RADIO);
}

int nf_radio_enable(int fd)
{
	uint8_t cmd = NF_CMD_ENABLE_RADIO;
	if (cps_serial_write_all(fd, &cmd, 1) != 0)
		return -1;
	return nf_expect_ack(fd, NF_CMD_ENABLE_RADIO);
}

int nf_radio_reboot(int fd)
{
	uint8_t cmd = NF_CMD_REBOOT;
	return cps_serial_write_all(fd, &cmd, 1);
}

int nf_eeprom_read_block(int fd, uint8_t block, uint8_t out[NF_EEPROM_BLOCK_SIZE])
{
	uint8_t req[2] = { NF_CMD_READ_EEPROM, block };
	if (cps_serial_write_all(fd, req, sizeof(req)) != 0)
		return -1;

	uint8_t reply[1 + NF_EEPROM_BLOCK_SIZE + 1];
	if (cps_serial_read_exact(fd, reply, sizeof(reply), CPS_SERIAL_DEFAULT_MS) != 0)
		return -1;
	if (reply[0] != NF_CMD_READ_EEPROM)
		return -1;

	memcpy(out, reply + 1, NF_EEPROM_BLOCK_SIZE);
	if (reply[1 + NF_EEPROM_BLOCK_SIZE] != nf_checksum(out, NF_EEPROM_BLOCK_SIZE))
		return -1;
	return 0;
}

int nf_eeprom_write_block(int fd, uint8_t block, const uint8_t data[NF_EEPROM_BLOCK_SIZE])
{
	uint8_t req[2 + NF_EEPROM_BLOCK_SIZE + 1];
	req[0] = NF_CMD_WRITE_EEPROM;
	req[1] = block;
	memcpy(req + 2, data, NF_EEPROM_BLOCK_SIZE);
	req[2 + NF_EEPROM_BLOCK_SIZE] = nf_checksum(data, NF_EEPROM_BLOCK_SIZE);

	if (cps_serial_write_all(fd, req, sizeof(req)) != 0)
		return -1;
	return nf_expect_ack(fd, NF_CMD_WRITE_EEPROM);
}

int nf_eeprom_read_all(int fd, uint8_t *eeprom, size_t size, nf_progress_fn cb, void *ctx)
{
	if (size != NF_EEPROM_NUM_BLOCKS * NF_EEPROM_BLOCK_SIZE)
		return -1;

	/* Recover from a prior interrupted session that left the radio disabled. */
	cps_serial_flush(fd);
	if (nf_ping(fd) != 0) {
		(void)nf_radio_enable(fd);
		cps_serial_flush(fd);
		if (nf_ping(fd) != 0)
			return -1;
	}

	if (nf_radio_disable(fd) != 0) {
		/* Already in programming mode? Try one enable/ping/disable cycle. */
		(void)nf_radio_enable(fd);
		cps_serial_flush(fd);
		if (nf_ping(fd) != 0 || nf_radio_disable(fd) != 0)
			return -1;
	}

	for (unsigned b = 0; b < NF_EEPROM_NUM_BLOCKS; b++) {
		if (nf_eeprom_read_block(fd, (uint8_t)b, eeprom + b * NF_EEPROM_BLOCK_SIZE) != 0) {
			nf_radio_enable(fd);
			return -1;
		}
		if (cb)
			cb(b + 1, NF_EEPROM_NUM_BLOCKS, ctx);
	}

	return nf_radio_enable(fd);
}

int nf_eeprom_write_all(int fd, const uint8_t *eeprom, size_t size, nf_progress_fn cb, void *ctx)
{
	if (size != NF_EEPROM_NUM_BLOCKS * NF_EEPROM_BLOCK_SIZE)
		return -1;

	if (nf_radio_disable(fd) != 0)
		return -1;

	for (unsigned b = 0; b < NF_EEPROM_NUM_BLOCKS; b++) {
		if (nf_eeprom_write_block(fd, (uint8_t)b,
					  eeprom + b * NF_EEPROM_BLOCK_SIZE) != 0) {
			nf_radio_enable(fd);
			return -1;
		}
		if (cb)
			cb(b + 1, NF_EEPROM_NUM_BLOCKS, ctx);
	}

	if (nf_radio_enable(fd) != 0)
		return -1;
	return nf_radio_reboot(fd);
}
