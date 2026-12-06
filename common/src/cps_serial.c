#define _DEFAULT_SOURCE
#define _GNU_SOURCE

#include "cps_serial.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include <sys/ioctl.h>
#include <sys/select.h>

static int read_sysfs_hex(const char *path, unsigned *out)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return -1;
	unsigned v = 0;
	int n = fscanf(f, "%x", &v);
	fclose(f);
	if (n != 1)
		return -1;
	*out = v;
	return 0;
}

static int tty_usb_ids(const char *ttyname, unsigned *vid, unsigned *pid)
{
	char path[256];

	snprintf(path, sizeof(path), "/sys/class/tty/%s/device/../idVendor", ttyname);
	if (read_sysfs_hex(path, vid) != 0) {
		snprintf(path, sizeof(path), "/sys/class/tty/%s/device/../../idVendor",
			 ttyname);
		if (read_sysfs_hex(path, vid) != 0)
			return -1;
	}

	snprintf(path, sizeof(path), "/sys/class/tty/%s/device/../idProduct", ttyname);
	if (read_sysfs_hex(path, pid) != 0) {
		snprintf(path, sizeof(path), "/sys/class/tty/%s/device/../../idProduct",
			 ttyname);
		if (read_sysfs_hex(path, pid) != 0)
			return -1;
	}
	return 0;
}

static int tty_is_candidate(const char *ttyname)
{
	return strncmp(ttyname, "ttyUSB", 6) == 0 ||
	       strncmp(ttyname, "ttyACM", 6) == 0;
}

static int tty_matches(const char *ttyname, const struct cps_usb_id *ids,
		       size_t nid)
{
	unsigned vid = 0, pid = 0;
	if (tty_usb_ids(ttyname, &vid, &pid) != 0)
		return 0;
	if (!ids || nid == 0)
		return 1;
	for (size_t i = 0; i < nid; i++) {
		if (vid == ids[i].vid && pid == ids[i].pid)
			return 1;
	}
	return 0;
}

static int tty_sysfs_str(const char *ttyname, const char *attr, char *out,
			 size_t out_sz)
{
	static const char *const rel[] = {
		"/sys/class/tty/%s/device/../%s",
		"/sys/class/tty/%s/device/../../%s",
	};
	char path[320];
	FILE *f;
	size_t n;

	if (!ttyname || !attr || !out || out_sz == 0)
		return -1;
	out[0] = '\0';
	for (size_t i = 0; i < sizeof(rel) / sizeof(rel[0]); i++) {
		snprintf(path, sizeof(path), rel[i], ttyname, attr);
		f = fopen(path, "r");
		if (!f)
			continue;
		if (!fgets(out, (int)out_sz, f)) {
			fclose(f);
			out[0] = '\0';
			continue;
		}
		fclose(f);
		n = strlen(out);
		while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r'))
			out[--n] = '\0';
		return out[0] ? 0 : -1;
	}
	return -1;
}

static const char *dev_ttyname(const char *dev_path)
{
	const char *slash;

	if (!dev_path)
		return NULL;
	slash = strrchr(dev_path, '/');
	return slash ? slash + 1 : dev_path;
}

int cps_serial_usb_product(const char *dev_path, char *out, size_t out_sz)
{
	return tty_sysfs_str(dev_ttyname(dev_path), "product", out, out_sz);
}

int cps_serial_usb_manufacturer(const char *dev_path, char *out, size_t out_sz)
{
	return tty_sysfs_str(dev_ttyname(dev_path), "manufacturer", out, out_sz);
}

int cps_serial_detect(char **out, int out_cap, const struct cps_usb_id *ids,
		      size_t nid)
{
	DIR *d = opendir("/sys/class/tty");
	if (!d)
		return -1;

	int n = 0;
	struct dirent *ent;
	while ((ent = readdir(d)) != NULL && n < out_cap) {
		if (!tty_is_candidate(ent->d_name))
			continue;
		if (!tty_matches(ent->d_name, ids, nid))
			continue;

		char *path = malloc(16 + strlen(ent->d_name));
		if (!path)
			break;
		sprintf(path, "/dev/%s", ent->d_name);
		out[n++] = path;
	}
	closedir(d);
	return n;
}

static speed_t baud_to_flag(int baud)
{
	switch (baud) {
	case 9600:
		return B9600;
	case 19200:
		return B19200;
	case 38400:
		return B38400;
	case 57600:
		return B57600;
	case 115200:
		return B115200;
	default:
		return B0;
	}
}

int cps_serial_open(const char *path, int baud)
{
	int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
	if (fd < 0)
		return -1;

	struct termios tio;
	if (tcgetattr(fd, &tio) != 0) {
		close(fd);
		return -1;
	}

	cfmakeraw(&tio);
	tio.c_cflag |= CLOCAL | CREAD;
	tio.c_cflag &= ~(PARENB | CSTOPB | CRTSCTS);
	tio.c_cflag = (tio.c_cflag & ~CSIZE) | CS8;

	speed_t sp = baud_to_flag(baud);
	if (sp != B0) {
		cfsetispeed(&tio, sp);
		cfsetospeed(&tio, sp);
	}

	tio.c_cc[VMIN] = 0;
	tio.c_cc[VTIME] = 0;

	if (tcsetattr(fd, TCSANOW, &tio) != 0) {
		close(fd);
		return -1;
	}

	int flags = fcntl(fd, F_GETFL, 0);
	if (flags >= 0)
		fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);

	cps_serial_flush(fd);
	return fd;
}

void cps_serial_close(int fd)
{
	if (fd >= 0)
		close(fd);
}

void cps_serial_flush(int fd)
{
	if (fd >= 0)
		tcflush(fd, TCIOFLUSH);
}

int cps_serial_set_baud(int fd, int baud)
{
	struct termios tio;
	speed_t sp;

	if (fd < 0)
		return -1;
	sp = baud_to_flag(baud);
	if (sp == B0)
		return -1;
	if (tcgetattr(fd, &tio) != 0)
		return -1;
	cfsetispeed(&tio, sp);
	cfsetospeed(&tio, sp);
	if (tcsetattr(fd, TCSANOW, &tio) != 0)
		return -1;
	cps_serial_flush(fd);
	return 0;
}

int cps_serial_set_dtr(int fd, int on)
{
	int status;

	if (fd < 0)
		return -1;
	if (ioctl(fd, TIOCMGET, &status) != 0)
		return -1;
	if (on)
		status |= TIOCM_DTR;
	else
		status &= ~TIOCM_DTR;
	return ioctl(fd, TIOCMSET, &status) == 0 ? 0 : -1;
}

int cps_serial_write_all(int fd, const void *buf, size_t len)
{
	const uint8_t *p = buf;
	size_t left = len;
	while (left > 0) {
		ssize_t n = write(fd, p, left);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (n == 0)
			return -1;
		p += (size_t)n;
		left -= (size_t)n;
	}
	return 0;
}

int cps_serial_read_exact(int fd, void *buf, size_t len, int timeout_ms)
{
	uint8_t *p = buf;
	size_t got = 0;
	while (got < len) {
		fd_set rfds;
		FD_ZERO(&rfds);
		FD_SET(fd, &rfds);
		struct timeval tv;
		tv.tv_sec = timeout_ms / 1000;
		tv.tv_usec = (timeout_ms % 1000) * 1000;
		int r = select(fd + 1, &rfds, NULL, NULL, &tv);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (r == 0)
			return -1;
		ssize_t n = read(fd, p + got, len - got);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (n == 0)
			return -1;
		got += (size_t)n;
	}
	return 0;
}

int cps_serial_wait_device(const char *path, int timeout_ms)
{
	int waited = 0;
	int step = 100;

	if (!path || !path[0])
		return -1;
	if (timeout_ms < 0)
		timeout_ms = 0;

	while (waited <= timeout_ms) {
		int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
		if (fd >= 0) {
			close(fd);
			return 0;
		}
		if (waited >= timeout_ms)
			break;
		usleep((useconds_t)step * 1000u);
		waited += step;
	}
	return -1;
}
