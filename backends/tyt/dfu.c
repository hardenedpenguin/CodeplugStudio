#define _DEFAULT_SOURCE

#include "dfu.h"

#include <libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define REQ_TO_HOST   0xA1
#define REQ_TO_DEVICE 0x21
#define REQ_DNLOAD    1
#define REQ_UPLOAD    2
#define REQ_GETSTATUS 3
#define REQ_CLRSTATUS 4
#define REQ_GETSTATE  5
#define REQ_ABORT     6

enum {
	APP_IDLE = 0,
	APP_DETACH = 1,
	DFU_IDLE = 2,
	DFU_DNLOAD_SYNC = 3,
	DFU_DNBUSY = 4,
	DFU_DNLOAD_IDLE = 5,
	DFU_MANIFEST_SYNC = 6,
	DFU_MANIFEST = 7,
	DFU_MANIFEST_WAIT_RESET = 8,
	DFU_UPLOAD_IDLE = 9,
	DFU_ERROR = 10,
};

struct tyt_dfu {
	libusb_context *ctx;
	libusb_device_handle *dev;
	uint8_t status[6];
};

int tyt_dfu_probe(void)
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
		if (d.idVendor == TYT_DFU_VID && d.idProduct == TYT_DFU_PID) {
			found = 1;
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	libusb_exit(ctx);
	return found ? 0 : -1;
}

struct tyt_dfu *tyt_dfu_open(void)
{
	struct tyt_dfu *d = calloc(1, sizeof(*d));
	libusb_device **lst = NULL;
	libusb_device *dev = NULL;
	int n, err;

	if (!d)
		return NULL;
	if (libusb_init(&d->ctx) < 0) {
		free(d);
		return NULL;
	}
	n = libusb_get_device_list(d->ctx, &lst);
	if (n < 0)
		goto fail;
	for (int i = 0; i < n; i++) {
		struct libusb_device_descriptor descr;
		if (libusb_get_device_descriptor(lst[i], &descr) != 0)
			continue;
		if (descr.idVendor == TYT_DFU_VID && descr.idProduct == TYT_DFU_PID) {
			libusb_ref_device(lst[i]);
			dev = lst[i];
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	lst = NULL;
	if (!dev)
		goto fail;

	err = libusb_open(dev, &d->dev);
	libusb_unref_device(dev);
	if (err < 0) {
		fprintf(stderr, "tyt: cannot open DFU device: %s\n",
			libusb_strerror(err));
		goto fail;
	}
	if (libusb_kernel_driver_active(d->dev, 0) == 1)
		(void)libusb_detach_kernel_driver(d->dev, 0);
	err = libusb_claim_interface(d->dev, 0);
	if (err < 0) {
		fprintf(stderr, "tyt: cannot claim DFU interface: %s\n",
			libusb_strerror(err));
		libusb_close(d->dev);
		d->dev = NULL;
		goto fail;
	}
	return d;

fail:
	tyt_dfu_close(d);
	return NULL;
}

void tyt_dfu_close(struct tyt_dfu *d)
{
	if (!d)
		return;
	if (d->dev) {
		libusb_release_interface(d->dev, 0);
		libusb_close(d->dev);
	}
	if (d->ctx)
		libusb_exit(d->ctx);
	free(d);
}

int tyt_dfu_is_open(const struct tyt_dfu *d)
{
	return d && d->dev != NULL;
}

static int get_status(struct tyt_dfu *d)
{
	int err = libusb_control_transfer(d->dev, REQ_TO_HOST, REQ_GETSTATUS, 0, 0,
					  d->status, 6, 2000);
	return err < 0 ? err : 0;
}

static int get_state(struct tyt_dfu *d, int *state)
{
	uint8_t st = 0;
	int err = libusb_control_transfer(d->dev, REQ_TO_HOST, REQ_GETSTATE, 0, 0, &st, 1,
					  2000);
	if (err < 0)
		return err;
	*state = st;
	return 0;
}

static int clear_status(struct tyt_dfu *d)
{
	int err = libusb_control_transfer(d->dev, REQ_TO_DEVICE, REQ_CLRSTATUS, 0, 0, NULL,
					  0, 2000);
	return err < 0 ? err : 0;
}

static int abort_req(struct tyt_dfu *d)
{
	int err = libusb_control_transfer(d->dev, REQ_TO_DEVICE, REQ_ABORT, 0, 0, NULL, 0,
					  2000);
	return err < 0 ? err : 0;
}

static int detach(struct tyt_dfu *d, int timeout_ms)
{
	int err = libusb_control_transfer(d->dev, REQ_TO_DEVICE, 0 /* DETACH */, timeout_ms,
					  0, NULL, 0, 2000);
	return err < 0 ? err : 0;
}

int tyt_dfu_wait_idle(struct tyt_dfu *d)
{
	int state, err;

	if (!tyt_dfu_is_open(d))
		return -1;
	for (;;) {
		if (get_state(d, &state) < 0)
			return -1;
		switch (state) {
		case DFU_IDLE:
			return 0;
		case APP_IDLE:
			err = detach(d, 1000);
			break;
		case DFU_ERROR:
			err = clear_status(d);
			break;
		case APP_DETACH:
		case DFU_DNBUSY:
		case DFU_MANIFEST_WAIT_RESET:
			usleep(100000);
			continue;
		default:
			err = abort_req(d);
			break;
		}
		if (err < 0)
			return -1;
	}
}

int tyt_dfu_download(struct tyt_dfu *d, unsigned block, uint8_t *data, unsigned len)
{
	int err;

	if (!tyt_dfu_is_open(d))
		return -1;
	err = libusb_control_transfer(d->dev, REQ_TO_DEVICE, REQ_DNLOAD, (uint16_t)block, 0,
				      data, (uint16_t)len, 5000);
	if (err < 0)
		return err;
	return get_status(d);
}

int tyt_dfu_upload(struct tyt_dfu *d, unsigned block, uint8_t *data, unsigned len)
{
	int err;

	if (!tyt_dfu_is_open(d))
		return -1;
	err = libusb_control_transfer(d->dev, REQ_TO_HOST, REQ_UPLOAD, (uint16_t)block, 0, data,
				      (uint16_t)len, 5000);
	if (err < 0)
		return err;
	return get_status(d);
}
