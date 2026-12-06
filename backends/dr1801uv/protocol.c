#define _DEFAULT_SOURCE

#include "protocol.h"
#include "util.h"

#include "cps_serial.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TIMEOUT_MS 5000

enum {
	CMD_REQUEST_INFO = 0x0000,
	CMD_ENTER_PROG = 0x0104,
	CMD_PREPARE_READ = 0x0100,
	CMD_START_READ = 0x0101,
	CMD_PREPARE_WRITE = 0x0102,
	CMD_WRITE_DONE = 0x0103,
};

static void msleep(unsigned ms)
{
	usleep((useconds_t)ms * 1000u);
}

static int send_cmd(struct dr_dev *dev, uint16_t command, const uint8_t *params,
		    uint8_t plen)
{
	uint8_t buf[255];
	uint8_t total = (uint8_t)(6 + plen);
	uint8_t crc = 0;

	if (!dev || plen > 249)
		return -1;
	memset(buf, 0, total);
	buf[0] = 0xaa;
	buf[1] = total;
	dr_put_u16_be(buf + 2, command);
	if (plen && params)
		memcpy(buf + 4, params, plen);
	for (int i = 0; i < 3 + plen; i++)
		crc ^= buf[1 + i];
	buf[4 + plen] = crc;
	buf[5 + plen] = 0xbb;
	return cps_serial_write_all(dev->fd, buf, total);
}

static int recv_cmd(struct dr_dev *dev, uint16_t *command, uint8_t *response,
		    uint8_t *rlen)
{
	uint8_t hdr[2], buf[255], crc = 0;
	uint8_t total, plen;

	if (!dev || !command || !rlen)
		return -1;
	if (cps_serial_read_exact(dev->fd, hdr, 2, TIMEOUT_MS) != 0)
		return -1;
	if (hdr[0] != 0xaa)
		return -1;
	total = hdr[1];
	if (total < 6)
		return -1;
	buf[0] = hdr[0];
	buf[1] = hdr[1];
	if (cps_serial_read_exact(dev->fd, buf + 2, total - 2, TIMEOUT_MS) != 0)
		return -1;
	for (int i = 1; i < total - 1; i++)
		crc ^= buf[i];
	if (crc != 0)
		return -1;
	*command = dr_u16_be(buf + 2);
	plen = (uint8_t)(total - 6);
	if (*rlen < plen)
		return -1;
	if (plen && response)
		memcpy(response, buf + 4, plen);
	*rlen = plen;
	return 0;
}

static int send_recv(struct dr_dev *dev, uint16_t command, const uint8_t *params,
		     uint8_t plen, uint8_t *response, uint8_t *rlen)
{
	uint16_t rcmd = 0;

	if (send_cmd(dev, command, params, plen) != 0)
		return -1;
	if (recv_cmd(dev, &rcmd, response, rlen) != 0)
		return -1;
	if ((rcmd & 0x7fffu) != command)
		return -1;
	return 0;
}

int dr_probe(char *dev_out, size_t dev_out_sz)
{
	static const struct cps_usb_id ids[] = { { DR_VID, DR_PID } };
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

int dr_open(struct dr_dev *dev, const char *path)
{
	if (!dev || !path)
		return -1;
	memset(dev, 0, sizeof(*dev));
	dev->fd = -1;
	dev->fd = cps_serial_open(path, DR_BAUD_CMD);
	if (dev->fd < 0)
		return -1;
	snprintf(dev->path, sizeof(dev->path), "%s", path);
	msleep(200);
	cps_serial_flush(dev->fd);
	return 0;
}

void dr_close(struct dr_dev *dev)
{
	if (!dev)
		return;
	if (dev->fd >= 0) {
		cps_serial_close(dev->fd);
		dev->fd = -1;
	}
	dev->in_prog = 0;
}

int dr_enter_program(struct dr_dev *dev)
{
	uint8_t resp[16];
	uint8_t rlen = sizeof(resp);

	if (!dev || dev->fd < 0)
		return -1;
	if (cps_serial_set_baud(dev->fd, DR_BAUD_CMD) != 0)
		return -1;
	msleep(100);
	cps_serial_flush(dev->fd);
	if (send_recv(dev, CMD_ENTER_PROG, NULL, 0, resp, &rlen) != 0)
		return -1;
	if (rlen != 1 || resp[0] != 0x01)
		return -1;
	dev->in_prog = 1;
	return 0;
}

int dr_identify(struct dr_dev *dev)
{
	uint8_t resp[255];
	uint8_t rlen = sizeof(resp);
	char *comma;

	if (!dev || dev->fd < 0)
		return -1;
	if (!dev->in_prog && dr_enter_program(dev) != 0)
		return -1;

	rlen = sizeof(resp);
	if (send_recv(dev, CMD_REQUEST_INFO, NULL, 0, resp, &rlen) != 0)
		return -1;
	if (rlen < 1 || resp[0] != 0x01)
		return -1;

	memset(dev->info, 0, sizeof(dev->info));
	if (rlen > 1) {
		size_t n = rlen - 1;
		if (n >= sizeof(dev->info))
			n = sizeof(dev->info) - 1;
		memcpy(dev->info, resp + 1, n);
	}

	/* Expected: "…,BF1801,…" */
	comma = strchr(dev->info, ',');
	if (!comma)
		return -1;
	{
		char *id = comma + 1;
		char *end = strchr(id, ',');
		size_t n = end ? (size_t)(end - id) : strlen(id);
		if (n >= sizeof(dev->model_id))
			n = sizeof(dev->model_id) - 1;
		memcpy(dev->model_id, id, n);
		dev->model_id[n] = '\0';
	}
	if (strcmp(dev->model_id, "BF1801") != 0)
		return -1;
	return 0;
}

int dr_read_codeplug(struct dr_dev *dev, uint8_t *data, size_t size,
		     void (*progress)(unsigned long done, unsigned long total,
				      void *ud),
		     void *ud)
{
	uint8_t req[4], resp[32];
	uint8_t rlen;
	uint32_t xfer;
	unsigned long done = 0;

	if (!dev || !data || size < DR_IMAGE_SIZE)
		return -1;
	if (!dev->in_prog && dr_enter_program(dev) != 0)
		return -1;

	dr_put_u32_be(req, DR_BAUD_READ);
	rlen = sizeof(resp);
	if (send_recv(dev, CMD_PREPARE_READ, req, 4, resp, &rlen) != 0)
		return -1;
	if (rlen < 5 || resp[0] != 0x01)
		return -1;
	xfer = dr_u32_be(resp + 1);
	if (xfer != DR_IMAGE_SIZE)
		return -1;

	if (cps_serial_set_baud(dev->fd, DR_BAUD_READ) != 0)
		return -1;
	msleep(1000);

	if (send_cmd(dev, CMD_START_READ, NULL, 0) != 0)
		return -1;
	/* Device streams raw bytes after START_READ — do not TCIOFLUSH. */
	while (done < xfer) {
		unsigned n = (unsigned)(xfer - done);
		if (n > 256)
			n = 256;
		if (cps_serial_read_exact(dev->fd, data + done, n, 2000) != 0) {
			(void)cps_serial_set_baud(dev->fd, DR_BAUD_CMD);
			return -1;
		}
		done += n;
		if (progress)
			progress(done, xfer, ud);
	}

	if (cps_serial_set_baud(dev->fd, DR_BAUD_CMD) != 0)
		return -1;
	msleep(250);
	return 0;
}

int dr_write_codeplug(struct dr_dev *dev, const uint8_t *data, size_t size,
		      void (*progress)(unsigned long done, unsigned long total,
				       void *ud),
		      void *ud)
{
	uint8_t req[12], resp[32];
	uint8_t rlen;
	uint16_t crc = 0;
	unsigned long offset = DR_WRITE_OFFSET;
	unsigned long left = DR_WRITE_SIZE;
	unsigned long total = DR_WRITE_SIZE;
	unsigned long done = 0;

	if (!dev || !data || size < DR_IMAGE_SIZE)
		return -1;
	if (!dev->in_prog && dr_enter_program(dev) != 0)
		return -1;

	for (unsigned i = 0; i < DR_WRITE_SIZE / 2; i++) {
		const uint8_t *p = data + DR_WRITE_OFFSET + 2u * i;
		crc ^= (uint16_t)p[0] | ((uint16_t)p[1] << 8);
	}

	dr_put_u16_be(req + 0, 0x0001);
	dr_put_u32_be(req + 2, DR_WRITE_SIZE);
	req[6] = (uint8_t)(crc & 0xff);
	req[7] = (uint8_t)((crc >> 8) & 0xff);
	dr_put_u32_be(req + 8, DR_BAUD_WRITE);

	rlen = sizeof(resp);
	if (send_recv(dev, CMD_PREPARE_WRITE, req, 12, resp, &rlen) != 0)
		return -1;
	if (rlen != 2 || resp[0] != 0x01)
		return -1;

	/* Write stays at command baud (9600). */
	if (cps_serial_set_baud(dev->fd, DR_BAUD_WRITE) != 0)
		return -1;
	msleep(1000);

	while (left) {
		unsigned n = left > 200 ? 200 : (unsigned)left;
		if (cps_serial_write_all(dev->fd, data + offset, n) != 0)
			return -1;
		offset += n;
		left -= n;
		done += n;
		if (progress)
			progress(done, total, ud);
	}

	{
		uint16_t rcmd = 0;
		uint8_t ack[8];
		uint8_t alen = sizeof(ack);
		if (recv_cmd(dev, &rcmd, ack, &alen) != 0)
			return -1;
		if ((rcmd & 0x7fffu) != CMD_WRITE_DONE || alen < 1 ||
		    ack[0] != 0x01)
			return -1;
	}

	if (cps_serial_set_baud(dev->fd, DR_BAUD_CMD) != 0)
		return -1;
	msleep(1000);
	return 0;
}
