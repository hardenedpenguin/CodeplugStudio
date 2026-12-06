#ifndef RADIODDITY_HID_H
#define RADIODDITY_HID_H

#include <stddef.h>
#include <stdint.h>

#define RD_HID_VID 0x15a2u
#define RD_HID_PID 0x0073u

struct rd_hid;

int rd_hid_probe(void);
struct rd_hid *rd_hid_open(void);
void rd_hid_close(struct rd_hid *h);

/*
 * Send a HID payload and receive a fixed-length reply body
 * (qdmr HIDevice::hid_send_recv framing).
 */
int rd_hid_send_recv(struct rd_hid *h, const uint8_t *data, unsigned nbytes,
		     uint8_t *rdata, unsigned rlength);

#endif /* RADIODDITY_HID_H */
