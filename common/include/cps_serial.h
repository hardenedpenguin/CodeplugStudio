#ifndef CPS_SERIAL_H
#define CPS_SERIAL_H

#include <stddef.h>
#include <stdint.h>

#define CPS_SERIAL_DEFAULT_MS 2000

struct cps_usb_id {
	uint16_t vid;
	uint16_t pid;
};

/* Open raw 8N1 serial; baud 0 keeps port default (typical for USB ACM). */
int cps_serial_open(const char *path, int baud);
void cps_serial_close(int fd);
int cps_serial_write_all(int fd, const void *buf, size_t len);
int cps_serial_read_exact(int fd, void *buf, size_t len, int timeout_ms);
void cps_serial_flush(int fd);
/* Change baud on an open port (DR-1801UV read/write speed switch). */
int cps_serial_set_baud(int fd, int baud);
/* Toggle DTR (needed by DM-32UV to leave program mode). on=1 asserts DTR. */
int cps_serial_set_dtr(int fd, int on);

/* Scan /dev for ttyACM/ttyUSB matching ids (NULL ids = any candidate).
 * Paths are malloc'd; returns count written into out[]. */
int cps_serial_detect(char **out, int out_cap,
		      const struct cps_usb_id *ids, size_t nid);

/* Read USB iProduct / iManufacturer for a /dev/tty* path (sysfs). */
int cps_serial_usb_product(const char *dev_path, char *out, size_t out_sz);
int cps_serial_usb_manufacturer(const char *dev_path, char *out, size_t out_sz);

/* Wait until path exists and can be opened read/write (AnyTone ACM reconnect). */
int cps_serial_wait_device(const char *path, int timeout_ms);

#endif /* CPS_SERIAL_H */
