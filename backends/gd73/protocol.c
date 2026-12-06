#define _DEFAULT_SOURCE

#include "protocol.h"

#include <libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define EP_OUT 0x02
#define EP_IN  0x81
#define TIMEOUT_MS 1000

struct gd73_dev {
	libusb_context *ctx;
	libusb_device_handle *dev;
	uint16_t last_seq;
};

static void put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

static uint16_t get_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/* Build C7000 packet: 68 | flags | cmd | sub | crc | len | payload | 10 */
static int build_packet(uint8_t *out, size_t out_cap, uint8_t flags,
			uint8_t cmd, uint8_t sub, const uint8_t *payload,
			uint16_t plen)
{
	size_t total = 9u + plen;
	uint32_t crc = 0xffff;

	if (total > out_cap)
		return -1;
	memset(out, 0, total);
	out[0] = 0x68;
	out[1] = flags;
	out[2] = cmd;
	out[3] = sub;
	put_u16_le(out + 6, plen);
	if (plen && payload)
		memcpy(out + 8, payload, plen);
	out[8 + plen] = 0x10;

	for (size_t i = 0; i < total / 2; i++) {
		uint16_t v = get_u16_le(out + 2 * i);
		if (crc < v)
			crc += 0xffff;
		crc -= v;
	}
	if (total % 2) {
		uint16_t v = out[total - 1];
		if (crc < v)
			crc += 0xffff;
		crc -= v;
	}
	put_u16_le(out + 4, (uint16_t)crc);
	return (int)total;
}

static int packet_ok(const uint8_t *buf, int n)
{
	uint16_t plen;
	if (n < 9 || buf[0] != 0x68)
		return 0;
	plen = get_u16_le(buf + 6);
	if (8 + plen >= n)
		return 0;
	return buf[8 + plen] == 0x10;
}

static int send_recv(struct gd73_dev *dev, const uint8_t *req, int req_len,
		     uint8_t *resp, int *resp_len)
{
	uint8_t buf[64];
	int xfer = 0, ret, retries;

	if (req_len > 64)
		return -1;
	memcpy(buf, req, (size_t)req_len);
	ret = libusb_bulk_transfer(dev->dev, EP_OUT, buf, req_len, &xfer,
				   TIMEOUT_MS);
	if (ret != 0)
		return -1;
	usleep(100000);

	for (retries = 0; retries < 10; retries++) {
		xfer = 0;
		ret = libusb_bulk_transfer(dev->dev, EP_IN, buf, 64, &xfer,
					   TIMEOUT_MS);
		if (ret != 0)
			return -1;
		if (xfer > 0 && buf[0] == 0x68)
			break;
	}
	if (retries >= 10 || !packet_ok(buf, xfer))
		return -1;
	if (resp && resp_len) {
		memcpy(resp, buf, (size_t)xfer);
		*resp_len = xfer;
	}
	return 0;
}

int gd73_probe(void)
{
	libusb_context *ctx = NULL;
	libusb_device **lst = NULL;
	int n, found = 0;

	if (libusb_init(&ctx) < 0)
		return -1;
	n = libusb_get_device_list(ctx, &lst);
	if (n < 0) {
		libusb_exit(ctx);
		return -1;
	}
	for (int i = 0; i < n; i++) {
		struct libusb_device_descriptor d;
		if (libusb_get_device_descriptor(lst[i], &d) != 0)
			continue;
		if (d.idVendor == GD73_VID && d.idProduct == GD73_PID) {
			found = 1;
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	libusb_exit(ctx);
	return found ? 0 : -1;
}

struct gd73_dev *gd73_open(void)
{
	struct gd73_dev *dev = calloc(1, sizeof(*dev));
	libusb_device **lst = NULL;
	libusb_device *match = NULL;
	int n, err;

	if (!dev)
		return NULL;
	dev->last_seq = 0xffff;
	if (libusb_init(&dev->ctx) < 0)
		goto fail;
	n = libusb_get_device_list(dev->ctx, &lst);
	if (n < 0)
		goto fail;
	for (int i = 0; i < n; i++) {
		struct libusb_device_descriptor d;
		if (libusb_get_device_descriptor(lst[i], &d) != 0)
			continue;
		if (d.idVendor == GD73_VID && d.idProduct == GD73_PID) {
			libusb_ref_device(lst[i]);
			match = lst[i];
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	if (!match)
		goto fail;
	err = libusb_open(match, &dev->dev);
	libusb_unref_device(match);
	if (err < 0)
		goto fail;
	if (libusb_kernel_driver_active(dev->dev, 0) == 1)
		(void)libusb_detach_kernel_driver(dev->dev, 0);
	if (libusb_claim_interface(dev->dev, 0) < 0) {
		libusb_close(dev->dev);
		dev->dev = NULL;
		goto fail;
	}
	return dev;
fail:
	if (dev) {
		if (dev->ctx)
			libusb_exit(dev->ctx);
		free(dev);
	}
	return NULL;
}

void gd73_close(struct gd73_dev *dev)
{
	if (!dev)
		return;
	if (dev->dev) {
		libusb_release_interface(dev->dev, 0);
		libusb_close(dev->dev);
	}
	if (dev->ctx)
		libusb_exit(dev->ctx);
	free(dev);
}

int gd73_enter_program(struct gd73_dev *dev)
{
	uint8_t req[16], resp[64];
	int req_len, resp_len = 0;

	if (!dev)
		return -1;
	for (int retry = 0; retry < 3; retry++) {
		req_len = build_packet(req, sizeof(req), 0x0f, 0x01, 0x04, NULL,
				       0);
		if (req_len < 0)
			return -1;
		if (send_recv(dev, req, req_len, resp, &resp_len) == 0)
			return 0;
		usleep(500000);
	}
	return -1;
}

int gd73_read_start(struct gd73_dev *dev)
{
	if (!dev)
		return -1;
	dev->last_seq = 0xffff;
	return 0;
}

int gd73_read_block(struct gd73_dev *dev, uint32_t addr, uint8_t *data)
{
	uint8_t req[32], resp[64], payload[2];
	int req_len, resp_len = 0;
	uint16_t seq = (uint16_t)(addr / GD73_BLOCK);
	uint16_t plen;

	if (!dev || !data || (addr % GD73_BLOCK) != 0)
		return -1;
	if ((uint16_t)(dev->last_seq + 1) != seq && !(dev->last_seq == 0xffff && seq == 0))
		return -1;

	if (dev->last_seq == 0xffff) {
		req_len = build_packet(req, sizeof(req), 0x0f, 0x01, 0x02, NULL,
				       0);
	} else {
		put_u16_le(payload, dev->last_seq);
		req_len = build_packet(req, sizeof(req), 0x0f, 0x04, 0x01,
				       payload, 2);
	}
	if (req_len < 0)
		return -1;
	if (send_recv(dev, req, req_len, resp, &resp_len) != 0)
		return -1;
	plen = get_u16_le(resp + 6);
	if (plen < 2 + GD73_BLOCK)
		return -1;
	dev->last_seq = get_u16_le(resp + 8);
	memcpy(data, resp + 10, GD73_BLOCK);
	return 0;
}

int gd73_read_finish(struct gd73_dev *dev)
{
	if (!dev)
		return -1;
	dev->last_seq = 0xffff;
	return 0;
}

int gd73_write_block(struct gd73_dev *dev, uint32_t addr, const uint8_t *data)
{
	uint8_t req[64], resp[64], payload[2 + GD73_BLOCK];
	int req_len, resp_len = 0;
	uint16_t seq;

	if (!dev || !data || (addr % GD73_BLOCK) != 0)
		return -1;
	seq = (uint16_t)(addr / GD73_BLOCK);
	put_u16_le(payload, seq);
	memcpy(payload + 2, data, GD73_BLOCK);
	req_len = build_packet(req, sizeof(req), 0x0f, 0x01, 0x00, payload,
			       (uint16_t)(2 + GD73_BLOCK));
	if (req_len < 0)
		return -1;
	return send_recv(dev, req, req_len, resp, &resp_len);
}
