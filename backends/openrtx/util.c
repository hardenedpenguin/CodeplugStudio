#include "util.h"

#include <ctype.h>
#include <string.h>

static const char m17_alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";

/* CRC-16/AUG-CCITT (poly 0x1021, init 0x1D0F) — matches rtxlink crc16::AUG_CCITT. */
uint16_t orx_crc16_aug_ccitt(const uint8_t *data, size_t len)
{
	uint16_t crc = 0x1d0f;

	for (size_t i = 0; i < len; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (int b = 0; b < 8; b++) {
			if (crc & 0x8000)
				crc = (uint16_t)((crc << 1) ^ 0x1021);
			else
				crc <<= 1;
		}
	}
	return crc;
}

uint32_t orx_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

void orx_put_u32_le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
	p[2] = (uint8_t)((v >> 16) & 0xff);
	p[3] = (uint8_t)((v >> 24) & 0xff);
}

uint16_t orx_u16_le(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

void orx_put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xff);
	p[1] = (uint8_t)((v >> 8) & 0xff);
}

uint64_t orx_u64_le(const uint8_t *p)
{
	uint64_t v = 0;
	for (int i = 0; i < 8; i++)
		v |= ((uint64_t)p[i]) << (8 * i);
	return v;
}

void orx_put_u64_le(uint8_t *p, uint64_t v)
{
	for (int i = 0; i < 8; i++)
		p[i] = (uint8_t)((v >> (8 * i)) & 0xff);
}

void orx_read_str(const uint8_t *p, size_t n, char *out, size_t out_sz)
{
	size_t i;

	if (!out || out_sz == 0)
		return;
	if (n >= out_sz)
		n = out_sz - 1;
	for (i = 0; i < n && p[i]; i++)
		out[i] = (char)p[i];
	out[i] = '\0';
}

void orx_write_str(uint8_t *p, size_t n, const char *s)
{
	size_t i = 0;

	memset(p, 0, n);
	if (!s)
		return;
	while (i < n && s[i]) {
		p[i] = (uint8_t)s[i];
		i++;
	}
}

void orx_m17_addr_to_callsign(const uint8_t addr[6], char *out, size_t out_sz)
{
	uint64_t v = 0;
	char tmp[10];
	int n = 0;

	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	if (!addr)
		return;
	for (int i = 0; i < 6; i++)
		v = (v << 8) | addr[i];
	if (v == 0 || v == 0xFFFFFFFFFFFFull)
		return;
	while (v > 0 && n < 9) {
		tmp[n++] = m17_alphabet[v % 40];
		v /= 40;
	}
	while (n > 0 && tmp[n - 1] == ' ')
		n--;
	if ((size_t)n >= out_sz)
		n = (int)out_sz - 1;
	for (int i = 0; i < n; i++)
		out[i] = tmp[i];
	out[n] = '\0';
}

int orx_m17_callsign_to_addr(const char *callsign, uint8_t addr[6])
{
	char padded[9];
	uint64_t v = 0;
	size_t len = 0;

	if (!addr)
		return -1;
	memset(addr, 0, 6);
	memset(padded, ' ', sizeof(padded));
	if (!callsign || !callsign[0])
		return 0;
	while (callsign[len] && len < 9) {
		char c = (char)toupper((unsigned char)callsign[len]);
		const char *p = strchr(m17_alphabet, c);
		if (!p)
			return -1;
		padded[len] = c;
		len++;
	}
	if (callsign[len])
		return -1; /* >9 chars */
	for (int i = 8; i >= 0; i--) {
		const char *p = strchr(m17_alphabet, padded[i]);
		int idx = p ? (int)(p - m17_alphabet) : 0;
		v = v * 40 + (uint64_t)idx;
	}
	for (int i = 5; i >= 0; i--) {
		addr[i] = (uint8_t)(v & 0xff);
		v >>= 8;
	}
	return 0;
}
