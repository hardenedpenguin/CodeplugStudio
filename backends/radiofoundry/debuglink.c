#define _DEFAULT_SOURCE

#include "debuglink.h"

#include "cps_serial.h"

#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/select.h>

static long ms_until(const struct timespec *deadline)
{
	struct timespec now;
	long ms;

	clock_gettime(CLOCK_MONOTONIC, &now);
	ms = (deadline->tv_sec - now.tv_sec) * 1000L +
	     (deadline->tv_nsec - now.tv_nsec) / 1000000L;
	return ms;
}

static void deadline_from_now(struct timespec *deadline, int timeout_ms)
{
	clock_gettime(CLOCK_MONOTONIC, deadline);
	deadline->tv_sec += timeout_ms / 1000;
	deadline->tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
	if (deadline->tv_nsec >= 1000000000L) {
		deadline->tv_sec += 1;
		deadline->tv_nsec -= 1000000000L;
	}
}

static uint16_t crc16_ccitt(const uint8_t *data, size_t n)
{
	uint16_t crc = 0xffffu;

	for (size_t i = 0; i < n; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (int b = 0; b < 8; b++)
			crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
					      : (uint16_t)(crc << 1);
	}
	return crc;
}

void rf_dl_init(struct rf_debuglink *dl, int fd)
{
	if (!dl)
		return;
	memset(dl, 0, sizeof(*dl));
	dl->fd = fd;
	dl->seq = 0x30;
}

void rf_dl_flush(struct rf_debuglink *dl)
{
	uint8_t junk[256];
	int flags;

	if (!dl || dl->fd < 0)
		return;
	dl->rx_len = 0;
	flags = fcntl(dl->fd, F_GETFL, 0);
	if (flags >= 0)
		fcntl(dl->fd, F_SETFL, flags | O_NONBLOCK);
	while (read(dl->fd, junk, sizeof(junk)) > 0)
		;
	if (flags >= 0)
		fcntl(dl->fd, F_SETFL, flags);
}

static int wait_readable(int fd, int timeout_ms)
{
	fd_set rfds;
	struct timeval tv;

	FD_ZERO(&rfds);
	FD_SET(fd, &rfds);
	tv.tv_sec = timeout_ms / 1000;
	tv.tv_usec = (timeout_ms % 1000) * 1000;
	return select(fd + 1, &rfds, NULL, NULL, &tv);
}

static int feed(struct rf_debuglink *dl, int timeout_ms)
{
	uint8_t tmp[512];
	ssize_t n;
	int w;

	if (dl->rx_len >= sizeof(dl->rx))
		return -1;
	w = wait_readable(dl->fd, timeout_ms);
	if (w <= 0)
		return w;
	n = read(dl->fd, tmp, sizeof(tmp));
	if (n < 0) {
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return 0;
		return -1;
	}
	if (n == 0)
		return -1;
	if (dl->rx_len + (size_t)n > sizeof(dl->rx))
		n = (ssize_t)(sizeof(dl->rx) - dl->rx_len);
	memcpy(dl->rx + dl->rx_len, tmp, (size_t)n);
	dl->rx_len += (size_t)n;
	return 1;
}

/* Pull one validated frame. Returns 0 and fills cmd/seq/payload, -1 none yet, -2 fatal. */
static int take_frame(struct rf_debuglink *dl, uint8_t *cmd, uint8_t *seq,
		      uint8_t *payload, size_t payload_cap, size_t *payload_len)
{
	size_t i = 0;

	while (i + 1 < dl->rx_len) {
		if (dl->rx[i] == RF_DL_SOF1 && dl->rx[i + 1] == RF_DL_SOF2)
			break;
		i++;
	}
	if (i > 0) {
		memmove(dl->rx, dl->rx + i, dl->rx_len - i);
		dl->rx_len -= i;
	}
	if (dl->rx_len < 8)
		return -1;
	{
		uint16_t plen = (uint16_t)dl->rx[4] | ((uint16_t)dl->rx[5] << 8);
		size_t total;
		uint16_t want, got;

		if (plen > 1024) {
			memmove(dl->rx, dl->rx + 1, dl->rx_len - 1);
			dl->rx_len -= 1;
			return -1;
		}
		total = 8u + plen;
		if (dl->rx_len < total)
			return -1;
		want = crc16_ccitt(dl->rx + 2, 4u + plen);
		got = (uint16_t)dl->rx[6 + plen] |
		      ((uint16_t)dl->rx[7 + plen] << 8);
		if (want != got) {
			memmove(dl->rx, dl->rx + 1, dl->rx_len - 1);
			dl->rx_len -= 1;
			return -1;
		}
		*cmd = dl->rx[2];
		*seq = dl->rx[3];
		*payload_len = plen;
		if (plen > payload_cap)
			plen = (uint16_t)payload_cap;
		if (plen && payload)
			memcpy(payload, dl->rx + 6, plen);
		memmove(dl->rx, dl->rx + total, dl->rx_len - total);
		dl->rx_len -= total;
		return 0;
	}
}

int rf_dl_request(struct rf_debuglink *dl, uint8_t cmd, const uint8_t *payload,
		  size_t payload_len, uint8_t *status, uint8_t *out,
		  size_t out_cap, size_t *out_len, int timeout_ms)
{
	uint8_t frame[8 + 64];
	uint8_t body[2 + 2 + 64];
	uint16_t crc;
	size_t body_len;
	int tries;

	if (!dl || dl->fd < 0 || payload_len > 64 || !status)
		return -1;
	if (out_len)
		*out_len = 0;

	/* Short timeouts are probes: one attempt so openfw fallback stays snappy. */
	tries = (timeout_ms > 0 && timeout_ms <= 500) ? 1 : 3;
	for (; tries > 0; tries--) {
		uint8_t rcmd, rseq;
		uint8_t pdata[1024 + 1];
		size_t plen = 0;
		struct timespec deadline;
		int per_try_ms = timeout_ms > 0 ? timeout_ms : 2000;

		deadline_from_now(&deadline, per_try_ms);

		dl->seq = (uint8_t)((dl->seq + 1) & 0xff);
		body[0] = cmd;
		body[1] = dl->seq;
		body[2] = (uint8_t)(payload_len & 0xff);
		body[3] = (uint8_t)((payload_len >> 8) & 0xff);
		if (payload_len && payload)
			memcpy(body + 4, payload, payload_len);
		body_len = 4 + payload_len;
		crc = crc16_ccitt(body, body_len);
		frame[0] = RF_DL_SOF1;
		frame[1] = RF_DL_SOF2;
		memcpy(frame + 2, body, body_len);
		frame[2 + body_len] = (uint8_t)(crc & 0xff);
		frame[3 + body_len] = (uint8_t)((crc >> 8) & 0xff);
		if (cps_serial_write_all(dl->fd, frame, 4 + body_len) != 0)
			return -1;

		for (;;) {
			int r;
			long left;
			int slice;

			/* Drain anything already buffered before waiting. */
			r = take_frame(dl, &rcmd, &rseq, pdata, sizeof(pdata),
				       &plen);
			if (r == 0) {
				if (rseq != dl->seq)
					continue;
				if (rcmd == RF_DL_CMD_ERROR) {
					*status = plen ? pdata[0] : 0xff;
					return 0;
				}
				if (rcmd != (uint8_t)(cmd | 0x80u) || plen < 1)
					return -1;
				*status = pdata[0];
				if (out_len)
					*out_len = plen > 1 ? plen - 1 : 0;
				if (out && out_cap && plen > 1) {
					size_t n = plen - 1;
					if (n > out_cap)
						n = out_cap;
					memcpy(out, pdata + 1, n);
					if (out_len)
						*out_len = n;
				}
				return 0;
			}

			left = ms_until(&deadline);
			if (left <= 0)
				break;
			slice = left > 50 ? 50 : (int)left;
			r = feed(dl, slice);
			if (r < 0)
				break;
		}
	}
	return -1;
}
