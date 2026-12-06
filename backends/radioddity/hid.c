#define _DEFAULT_SOURCE

#include "hid.h"

#include <libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HID_INTERFACE 0
#define TIMEOUT_MSEC  500
#define MAX_RETRY     20

struct rd_hid {
	libusb_context *ctx;
	libusb_device_handle *dev;
	struct libusb_transfer *transfer;
	unsigned char receive_buf[42];
	volatile int nbytes_received;
	volatile int transfer_done; /* 1 when callback has fired */
};

int rd_hid_probe(void)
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
		if (d.idVendor == RD_HID_VID && d.idProduct == RD_HID_PID) {
			found = 1;
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	libusb_exit(ctx);
	return found ? 0 : -1;
}

struct rd_hid *rd_hid_open(void)
{
	struct rd_hid *h = calloc(1, sizeof(*h));
	libusb_device **lst = NULL;
	libusb_device *dev = NULL;
	int n, err;

	if (!h)
		return NULL;
	if (libusb_init(&h->ctx) < 0) {
		free(h);
		return NULL;
	}
	n = libusb_get_device_list(h->ctx, &lst);
	if (n < 0)
		goto fail;
	for (int i = 0; i < n; i++) {
		struct libusb_device_descriptor d;
		if (libusb_get_device_descriptor(lst[i], &d) != 0)
			continue;
		if (d.idVendor == RD_HID_VID && d.idProduct == RD_HID_PID) {
			libusb_ref_device(lst[i]);
			dev = lst[i];
			break;
		}
	}
	libusb_free_device_list(lst, 1);
	lst = NULL;
	if (!dev)
		goto fail;

	err = libusb_open(dev, &h->dev);
	libusb_unref_device(dev);
	if (err < 0)
		goto fail;

	if (libusb_kernel_driver_active(h->dev, HID_INTERFACE) == 1)
		(void)libusb_detach_kernel_driver(h->dev, HID_INTERFACE);

	err = libusb_claim_interface(h->dev, HID_INTERFACE);
	if (err < 0) {
		libusb_close(h->dev);
		h->dev = NULL;
		goto fail;
	}
	return h;

fail:
	if (h) {
		if (h->ctx)
			libusb_exit(h->ctx);
		free(h);
	}
	return NULL;
}

void rd_hid_close(struct rd_hid *h)
{
	if (!h)
		return;
	if (h->transfer) {
		libusb_free_transfer(h->transfer);
		h->transfer = NULL;
	}
	if (h->dev) {
		libusb_release_interface(h->dev, HID_INTERFACE);
		libusb_close(h->dev);
		h->dev = NULL;
	}
	if (h->ctx) {
		libusb_exit(h->ctx);
		h->ctx = NULL;
	}
	free(h);
}

static void read_callback(struct libusb_transfer *t)
{
	struct rd_hid *self = t->user_data;

	switch (t->status) {
	case LIBUSB_TRANSFER_COMPLETED:
		memcpy(self->receive_buf, t->buffer, (size_t)t->actual_length);
		self->nbytes_received = t->actual_length;
		break;
	case LIBUSB_TRANSFER_TIMED_OUT:
		self->nbytes_received = LIBUSB_ERROR_TIMEOUT;
		break;
	case LIBUSB_TRANSFER_NO_DEVICE:
		self->nbytes_received = LIBUSB_ERROR_NO_DEVICE;
		break;
	case LIBUSB_TRANSFER_CANCELLED:
		self->nbytes_received = LIBUSB_ERROR_INTERRUPTED;
		break;
	default:
		self->nbytes_received = LIBUSB_ERROR_IO;
		break;
	}
	self->transfer_done = 1;
}

/* Wait until the active interrupt transfer completes or is cancelled. */
static void wait_transfer_done(struct rd_hid *h)
{
	while (!h->transfer_done)
		(void)libusb_handle_events(h->ctx);
}

static void cancel_pending_receive(struct rd_hid *h)
{
	if (!h->transfer || h->transfer_done)
		return;
	(void)libusb_cancel_transfer(h->transfer);
	wait_transfer_done(h);
}

static int write_read(struct rd_hid *h, const unsigned char *data, unsigned length,
		      unsigned char *reply, unsigned rlength)
{
	unsigned char local[42];
	size_t nretry = 0;
	int result;
	int submitted;

	if (!h->transfer)
		h->transfer = libusb_alloc_transfer(0);
	if (!h->transfer)
		return -1;

	if (rlength > sizeof(local))
		return -1;

	libusb_fill_interrupt_transfer(h->transfer, h->dev,
				       LIBUSB_RECIPIENT_INTERFACE | LIBUSB_ENDPOINT_IN,
				       local, (int)rlength, read_callback, h,
				       TIMEOUT_MSEC);

again:
	h->nbytes_received = 0;
	h->transfer_done = 0;
	submitted = libusb_submit_transfer(h->transfer);
	if (submitted < 0)
		return submitted;

	result = libusb_control_transfer(
		h->dev,
		LIBUSB_REQUEST_TYPE_CLASS | LIBUSB_RECIPIENT_INTERFACE |
			LIBUSB_ENDPOINT_OUT,
		0x09 /* Set_Report */, (2 /* output */ << 8) | 0, HID_INTERFACE,
		(unsigned char *)data, (uint16_t)length, TIMEOUT_MSEC);
	if (result < 0) {
		cancel_pending_receive(h);
		return -1;
	}

	while (!h->transfer_done) {
		result = libusb_handle_events(h->ctx);
		if (result < 0 && result != LIBUSB_ERROR_BUSY &&
		    result != LIBUSB_ERROR_TIMEOUT &&
		    result != LIBUSB_ERROR_OVERFLOW &&
		    result != LIBUSB_ERROR_INTERRUPTED) {
			cancel_pending_receive(h);
			return result;
		}
	}

	if (h->nbytes_received == LIBUSB_ERROR_TIMEOUT && nretry < MAX_RETRY) {
		/*
		 * Drain a late reply that may still be in flight before the
		 * next submit so it cannot be attributed to the wrong block.
		 */
		h->nbytes_received = 0;
		h->transfer_done = 0;
		if (libusb_submit_transfer(h->transfer) == 0) {
			/* Short drain window; ignore whatever arrives. */
			for (int i = 0; i < 5 && !h->transfer_done; i++)
				(void)libusb_handle_events_timeout_completed(
					h->ctx, &(struct timeval){ 0, 50000 },
					NULL);
			if (!h->transfer_done)
				cancel_pending_receive(h);
		}
		nretry++;
		goto again;
	}
	if (h->nbytes_received < 0)
		return h->nbytes_received;

	memcpy(reply, h->receive_buf, (size_t)h->nbytes_received);
	return h->nbytes_received;
}

int rd_hid_send_recv(struct rd_hid *h, const uint8_t *data, unsigned nbytes,
		     uint8_t *rdata, unsigned rlength)
{
	unsigned char buf[42];
	unsigned char reply[42];
	int reply_len;

	if (!h || !h->dev || nbytes > 38 || rlength > 38)
		return -1;

	memset(buf, 0, sizeof(buf));
	buf[0] = 1;
	buf[1] = 0;
	buf[2] = (unsigned char)nbytes;
	buf[3] = (unsigned char)(nbytes >> 8);
	if (nbytes > 0 && data)
		memcpy(buf + 4, data, nbytes);

	reply_len = write_read(h, buf, sizeof(buf), reply, sizeof(reply));
	if (reply_len < 0)
		return -1;
	if (reply_len != (int)sizeof(reply))
		return -1;
	if (reply[0] != 3 || reply[1] != 0 || reply[3] != 0)
		return -1;
	if (reply[2] != rlength)
		return -1;
	if (rdata && rlength)
		memcpy(rdata, reply + 4, rlength);
	return 0;
}
