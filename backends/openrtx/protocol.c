#define _DEFAULT_SOURCE

#include "protocol.h"
#include "util.h"

#include "cps_serial.h"

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SLIP_END 0xC0
#define SLIP_ESC 0xDB
#define SLIP_ESC_END 0xDC
#define SLIP_ESC_ESC 0xDD

#define DAT_PAYLOAD 1022

static int write_all(int fd, const uint8_t *buf, size_t len)
{
	size_t off = 0;
	while (off < len) {
		ssize_t n = write(fd, buf + off, len - off);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (n == 0)
			return -1;
		off += (size_t)n;
	}
	return 0;
}

static int read_byte(int fd, uint8_t *b, int timeout_ms)
{
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	int pr;
	ssize_t n;

	pr = poll(&pfd, 1, timeout_ms);
	if (pr <= 0)
		return -1;
	n = read(fd, b, 1);
	if (n != 1)
		return -1;
	return 0;
}

int orx_frame_send(int fd, uint8_t proto, const uint8_t *payload, size_t len)
{
	uint8_t *plain = NULL;
	uint8_t *enc = NULL;
	size_t plain_len = 1 + len + 2;
	size_t enc_cap;
	size_t ei = 0;
	uint16_t crc;
	int rc = -1;

	plain = malloc(plain_len);
	if (!plain)
		return -1;
	plain[0] = proto;
	if (len && payload)
		memcpy(plain + 1, payload, len);
	crc = orx_crc16_aug_ccitt(plain, 1 + len);
	plain[1 + len] = (uint8_t)(crc & 0xff);
	plain[1 + len + 1] = (uint8_t)((crc >> 8) & 0xff);

	enc_cap = 2 + plain_len * 2;
	enc = malloc(enc_cap);
	if (!enc)
		goto out;
	enc[ei++] = SLIP_END;
	for (size_t i = 0; i < plain_len; i++) {
		uint8_t b = plain[i];
		if (b == SLIP_END) {
			enc[ei++] = SLIP_ESC;
			enc[ei++] = SLIP_ESC_END;
		} else if (b == SLIP_ESC) {
			enc[ei++] = SLIP_ESC;
			enc[ei++] = SLIP_ESC_ESC;
		} else {
			enc[ei++] = b;
		}
	}
	enc[ei++] = SLIP_END;
	rc = write_all(fd, enc, ei);
out:
	free(plain);
	free(enc);
	return rc;
}

int orx_frame_recv(int fd, uint8_t *proto_out, uint8_t *payload, size_t payload_cap,
		   int timeout_ms)
{
	uint8_t buf[4096];
	size_t n = 0;
	int in_frame = 0;
	int escaped = 0;
	uint16_t crc_got, crc_calc;

	for (;;) {
		uint8_t b;
		if (read_byte(fd, &b, timeout_ms) != 0)
			return -1;
		if (b == SLIP_END) {
			if (!in_frame) {
				in_frame = 1;
				n = 0;
				escaped = 0;
				continue;
			}
			if (n == 0)
				continue; /* consecutive END */
			break;
		}
		if (!in_frame)
			continue;
		if (escaped) {
			if (b == SLIP_ESC_END)
				b = SLIP_END;
			else if (b == SLIP_ESC_ESC)
				b = SLIP_ESC;
			else
				return -1;
			escaped = 0;
		} else if (b == SLIP_ESC) {
			escaped = 1;
			continue;
		}
		if (n >= sizeof(buf))
			return -1;
		buf[n++] = b;
	}

	if (n < 3)
		return -1;
	crc_got = (uint16_t)buf[n - 2] | ((uint16_t)buf[n - 1] << 8);
	crc_calc = orx_crc16_aug_ccitt(buf, n - 2);
	if (crc_got != crc_calc)
		return -1;
	*proto_out = buf[0];
	{
		size_t plen = n - 3;
		if (plen > payload_cap)
			plen = payload_cap;
		if (plen && payload)
			memcpy(payload, buf + 1, plen);
		return (int)plen;
	}
}

static int cat_transact(int fd, const uint8_t *req, size_t req_len, uint8_t *resp,
			size_t resp_cap, int *resp_len)
{
	uint8_t proto;
	int n;
	int tries = 0;

	if (orx_frame_send(fd, ORX_PROTO_CAT, req, req_len) != 0)
		return -1;
	for (;;) {
		n = orx_frame_recv(fd, &proto, resp, resp_cap, 2000);
		if (n < 0)
			return -1;
		if (proto == ORX_PROTO_CAT) {
			*resp_len = n;
			return 0;
		}
		if (++tries > 8)
			return -1;
	}
}

int orx_cat_info(int fd, char *out, size_t out_sz)
{
	uint8_t req[3] = { 0x47, 'I', 'N' }; /* GET 'IN' */
	uint8_t resp[64];
	int n = 0;

	if (!out || out_sz == 0)
		return -1;
	out[0] = '\0';
	if (cat_transact(fd, req, sizeof(req), resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 1)
		return -1;
	if (resp[0] == 0x41) /* ACK error */
		return -1;
	if (resp[0] != 0x44) /* DATA */
		return -1;
	{
		size_t len = (size_t)(n - 1);
		if (len >= out_sz)
			len = out_sz - 1;
		memcpy(out, resp + 1, len);
		out[len] = '\0';
		/* Trim trailing NULs / spaces */
		while (len > 0 && (out[len - 1] == '\0' || out[len - 1] == ' ')) {
			out[--len] = '\0';
		}
	}
	return 0;
}

int orx_cat_ftm(int fd)
{
	uint8_t req[3] = { 0x53, 'F', 'T' }; /* SET 'FT' */
	uint8_t resp[8];
	int n = 0;

	if (cat_transact(fd, req, sizeof(req), resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 2 || resp[0] != 0x41 || resp[1] != 0)
		return -1;
	return 0;
}

static int fmp_transact(int fd, const uint8_t *req, size_t req_len, uint8_t *resp,
			size_t resp_cap, int *resp_len)
{
	uint8_t proto;
	int n;
	int tries = 0;

	if (orx_frame_send(fd, ORX_PROTO_FMP, req, req_len) != 0)
		return -1;
	for (;;) {
		n = orx_frame_recv(fd, &proto, resp, resp_cap, 3000);
		if (n < 0)
			return -1;
		if (proto == ORX_PROTO_FMP) {
			*resp_len = n;
			return 0;
		}
		if (++tries > 8)
			return -1;
	}
}

int orx_fmp_meminfo(int fd, struct orx_meminfo *out, size_t cap, size_t *n_out)
{
	uint8_t req[2] = { 0x01, 0x00 }; /* MEMINFO, 0 params */
	uint8_t resp[2048];
	int n = 0;
	size_t count = 0;
	size_t off;

	if (!out || !n_out)
		return -1;
	*n_out = 0;
	if (fmp_transact(fd, req, sizeof(req), resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 3 || resp[0] != 0x01 || resp[1] != 0)
		return -1;
	{
		uint8_t nargs = resp[2];
		off = 3 + nargs; /* skip lengths then args */
		if (off > (size_t)n)
			return -1;
		/* lengths at resp[3..3+nargs) */
		for (uint8_t i = 0; i < nargs && count < cap; i++) {
			uint8_t alen = resp[3 + i];
			if (off + alen > (size_t)n)
				break;
			if (alen >= 32) {
				out[count].size = orx_u32_le(resp + off);
				out[count].flags = resp[off + 4];
				orx_read_str(resp + off + 5, 27, out[count].name,
					     sizeof(out[count].name));
				count++;
			}
			off += alen;
		}
	}
	*n_out = count;
	return 0;
}

static int dat_send_ack(int fd)
{
	uint8_t ack = 0x06;
	return orx_frame_send(fd, ORX_PROTO_DAT, &ack, 1);
}

static int dat_send_bytes(int fd, const uint8_t *data, size_t size,
			  void (*progress)(unsigned long done, unsigned long total,
					   const char *msg, void *ud),
			  void *ud, const char *msg);
static int dat_recv_bytes(int fd, uint8_t *buf, size_t size,
			  void (*progress)(unsigned long done, unsigned long total,
					   const char *msg, void *ud),
			  void *ud, const char *msg);

static int dat_wait_ack(int fd)
{
	uint8_t proto, payload[8];
	int n, tries = 0;

	for (;;) {
		n = orx_frame_recv(fd, &proto, payload, sizeof(payload), 3000);
		if (n < 0)
			return -1;
		if (proto == ORX_PROTO_DAT) {
			return (n >= 1 && payload[0] == 0x06) ? 0 : -1;
		}
		if (++tries > 16)
			return -1;
	}
}

int orx_fmp_dump(int fd, unsigned mem_index, size_t expected_size, uint8_t **data_out,
		 size_t *size_out,
		 void (*progress)(unsigned long done, unsigned long total, const char *msg,
				  void *ud),
		 void *ud)
{
	uint8_t req[8];
	uint8_t resp[64];
	int n = 0;
	uint8_t *buf = NULL;
	size_t size;

	if (!data_out || !size_out)
		return -1;
	*data_out = NULL;
	*size_out = 0;
	if (expected_size == 0 || expected_size > 16u * 1024u * 1024u)
		return -1;
	size = expected_size;

	req[0] = 0x02; /* DUMP */
	req[1] = 0x01; /* 1 param */
	req[2] = 0x01; /* param len */
	req[3] = (uint8_t)mem_index;
	if (fmp_transact(fd, req, 4, resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 2 || resp[0] != 0x02 || resp[1] != 0)
		return -1;
	buf = malloc(size);
	if (!buf)
		return -1;
	if (dat_recv_bytes(fd, buf, size, progress, ud, "OpenRTX dump") != 0) {
		free(buf);
		return -1;
	}
	*data_out = buf;
	*size_out = size;
	return 0;
}

static int dat_send_bytes(int fd, const uint8_t *data, size_t size,
			  void (*progress)(unsigned long done, unsigned long total,
					   const char *msg, void *ud),
			  void *ud, const char *msg)
{
	size_t sent = 0;
	unsigned block = 0;

	while (sent < size) {
		uint8_t frame[2 + DAT_PAYLOAD];
		size_t chunk = size - sent;
		if (chunk > DAT_PAYLOAD)
			chunk = DAT_PAYLOAD;
		frame[0] = (uint8_t)block;
		frame[1] = (uint8_t)(255 - (uint8_t)block);
		memcpy(frame + 2, data + sent, chunk);
		if (orx_frame_send(fd, ORX_PROTO_DAT, frame, 2 + chunk) != 0)
			return -1;
		if (dat_wait_ack(fd) != 0)
			return -1;
		sent += chunk;
		block++;
		if (progress)
			progress((unsigned long)sent, (unsigned long)size, msg, ud);
	}
	return 0;
}

static int dat_recv_bytes(int fd, uint8_t *buf, size_t size,
			  void (*progress)(unsigned long done, unsigned long total,
					   const char *msg, void *ud),
			  void *ud, const char *msg)
{
	size_t got = 0;
	int prev_block = -1;

	if (dat_send_ack(fd) != 0)
		return -1;
	while (got < size) {
		uint8_t proto, payload[1100];
		int pn;
		uint8_t blk, inv;
		size_t chunk;

		pn = orx_frame_recv(fd, &proto, payload, sizeof(payload), 5000);
		if (pn < 2 || proto != ORX_PROTO_DAT)
			return -1;
		blk = payload[0];
		inv = payload[1];
		if ((uint8_t)(blk + inv) != 255)
			return -1;
		if (prev_block < 0) {
			if (blk != 0 && blk != 1)
				return -1;
		} else if ((int)blk != prev_block + 1) {
			return -1;
		}
		prev_block = (int)blk;
		chunk = (size_t)pn - 2;
		if (got + chunk > size)
			chunk = size - got;
		memcpy(buf + got, payload + 2, chunk);
		got += chunk;
		if (dat_send_ack(fd) != 0)
			return -1;
		if (progress)
			progress((unsigned long)got, (unsigned long)size, msg, ud);
	}
	return 0;
}

int orx_fmp_flash(int fd, unsigned mem_index, const uint8_t *data, size_t size,
		  void (*progress)(unsigned long done, unsigned long total, const char *msg,
				   void *ud),
		  void *ud)
{
	uint8_t req[16];
	uint8_t resp[32];
	int n = 0;

	if (!data || size == 0)
		return -1;

	req[0] = 0x03; /* FLASH */
	req[1] = 0x01; /* 1 param (mem index); size comes from DAT stream */
	req[2] = 0x01;
	req[3] = (uint8_t)mem_index;
	if (fmp_transact(fd, req, 4, resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 2 || resp[0] != 0x03 || resp[1] != 0)
		return -1;
	return dat_send_bytes(fd, data, size, progress, ud, "OpenRTX flash");
}

static int fmp_parse_args(const uint8_t *resp, int n, uint8_t expect_cmd,
			  uint8_t *arglens, size_t *arg_off, uint8_t *nargs_out)
{
	uint8_t nargs;
	size_t off;

	if (n < 3 || resp[0] != expect_cmd || resp[1] != 0)
		return -1;
	nargs = resp[2];
	if ((size_t)n < 3 + (size_t)nargs)
		return -1;
	for (uint8_t i = 0; i < nargs; i++)
		arglens[i] = resp[3 + i];
	off = 3 + nargs;
	*arg_off = off;
	*nargs_out = nargs;
	return 0;
}

int orx_fmp_list(int fd, const char *path, char *names_out, size_t names_cap, size_t *n_out)
{
	uint8_t req[160];
	uint8_t resp[2048];
	int n = 0;
	size_t plen;
	uint8_t arglens[32];
	size_t arg_off = 0;
	uint8_t nargs = 0;
	size_t count = 0;
	size_t w = 0;

	if (!path || !names_out || !n_out || names_cap == 0)
		return -1;
	*n_out = 0;
	names_out[0] = '\0';
	plen = strlen(path);
	if (plen == 0 || plen > 128)
		return -1;
	req[0] = 0x06; /* LIST */
	req[1] = 0x01;
	req[2] = (uint8_t)plen;
	memcpy(req + 3, path, plen);
	if (fmp_transact(fd, req, 3 + plen, resp, sizeof(resp), &n) != 0)
		return -1;
	if (fmp_parse_args(resp, n, 0x06, arglens, &arg_off, &nargs) != 0)
		return -1;
	for (uint8_t i = 0; i < nargs; i++) {
		uint8_t alen = arglens[i];
		if (arg_off + alen > (size_t)n)
			break;
		if (w + alen + 2 > names_cap)
			break;
		memcpy(names_out + w, resp + arg_off, alen);
		w += alen;
		names_out[w++] = '\0';
		arg_off += alen;
		count++;
	}
	if (w < names_cap)
		names_out[w] = '\0';
	*n_out = count;
	return 0;
}

int orx_fmp_read_file(int fd, const char *path, uint8_t **data_out, size_t *size_out,
		      void (*progress)(unsigned long done, unsigned long total, const char *msg,
				       void *ud),
		      void *ud)
{
	uint8_t req[160];
	uint8_t resp[64];
	int n = 0;
	size_t plen;
	uint8_t arglens[8];
	size_t arg_off = 0;
	uint8_t nargs = 0;
	uint32_t size;
	uint8_t *buf;

	if (!path || !data_out || !size_out)
		return -1;
	*data_out = NULL;
	*size_out = 0;
	plen = strlen(path);
	if (plen == 0 || plen > 128)
		return -1;
	req[0] = 0x04; /* READ */
	req[1] = 0x01;
	req[2] = (uint8_t)plen;
	memcpy(req + 3, path, plen);
	if (fmp_transact(fd, req, 3 + plen, resp, sizeof(resp), &n) != 0)
		return -1;
	if (fmp_parse_args(resp, n, 0x04, arglens, &arg_off, &nargs) != 0)
		return -1;
	if (nargs < 1 || arglens[0] < 4 || arg_off + 4 > (size_t)n)
		return -1;
	size = orx_u32_le(resp + arg_off);
	if (size == 0 || size > 16u * 1024u * 1024u)
		return -1;
	buf = malloc(size);
	if (!buf)
		return -1;
	if (dat_recv_bytes(fd, buf, size, progress, ud, "OpenRTX file read") != 0) {
		free(buf);
		return -1;
	}
	*data_out = buf;
	*size_out = size;
	return 0;
}

int orx_fmp_write_file(int fd, const char *path, const uint8_t *data, size_t size,
		       void (*progress)(unsigned long done, unsigned long total,
					const char *msg, void *ud),
		       void *ud)
{
	uint8_t req[200];
	uint8_t resp[32];
	int n = 0;
	size_t plen;

	if (!path || !data || size == 0)
		return -1;
	plen = strlen(path);
	if (plen == 0 || plen > 128 || size > 0xffffffffu)
		return -1;
	req[0] = 0x05; /* WRITE */
	req[1] = 0x02;
	req[2] = (uint8_t)plen;
	req[3] = 4;
	memcpy(req + 4, path, plen);
	orx_put_u32_le(req + 4 + plen, (uint32_t)size);
	if (fmp_transact(fd, req, 4 + plen + 4, resp, sizeof(resp), &n) != 0)
		return -1;
	if (n < 2 || resp[0] != 0x05 || resp[1] != 0)
		return -1;
	return dat_send_bytes(fd, data, size, progress, ud, "OpenRTX file write");
}
