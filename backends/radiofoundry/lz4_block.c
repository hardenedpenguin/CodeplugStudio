#include "lz4_block.h"

#include <string.h>

#ifndef UINT32_MAX
#define UINT32_MAX 0xffffffffu
#endif

int rf_lz4_decode(const uint8_t *src, size_t src_len, uint8_t *dst,
		  size_t dst_cap)
{
	size_t i = 0;
	size_t o = 0;

	if (!src || !dst)
		return -1;

	while (i < src_len) {
		uint8_t tok;
		size_t lit, ml, off, start, k;

		if (i >= src_len)
			return -1;
		tok = src[i++];
		lit = tok >> 4;
		if (lit == 15) {
			uint8_t b;
			do {
				if (i >= src_len)
					return -1;
				b = src[i++];
				lit += b;
			} while (b == 255);
		}
		if (i + lit > src_len || o + lit > dst_cap)
			return -1;
		memcpy(dst + o, src + i, lit);
		i += lit;
		o += lit;
		if (i >= src_len)
			break;
		if (i + 2 > src_len)
			return -1;
		off = (size_t)src[i] | ((size_t)src[i + 1] << 8);
		i += 2;
		ml = tok & 15u;
		if (ml == 15) {
			uint8_t b;
			do {
				if (i >= src_len)
					return -1;
				b = src[i++];
				ml += b;
			} while (b == 255);
		}
		ml += 4;
		if (off == 0 || off > o || o + ml > dst_cap)
			return -1;
		start = o - off;
		if (off >= ml) {
			memcpy(dst + o, dst + start, ml);
			o += ml;
		} else {
			for (k = 0; k < ml; k++)
				dst[o++] = dst[start + k];
		}
	}
	return o == dst_cap ? 0 : -1;
}

static void emit_ext(uint8_t **p, size_t *left, size_t v)
{
	while (v >= 255) {
		if (!*left)
			return;
		*(*p)++ = 255;
		(*left)--;
		v -= 255;
	}
	if (*left) {
		*(*p)++ = (uint8_t)v;
		(*left)--;
	}
}

int rf_lz4_encode(const uint8_t *src, size_t src_len, uint8_t *dst,
		  size_t dst_cap)
{
	/* Greedy hash table encoder matching RadioFoundry stubtool.lz4_encode. */
	uint32_t seen[4096];
	uint8_t *out = dst;
	size_t left = dst_cap;
	size_t ip = 0;
	size_t anchor = 0;
	size_t n = src_len;
	int i;

	if (!src || !dst || dst_cap < 16)
		return -1;
	for (i = 0; i < 4096; i++)
		seen[i] = UINT32_MAX;

	while (n >= 13 && ip + 12 <= n) {
		uint32_t key;
		uint32_t ref;
		size_t slot;
		size_t ml;
		size_t lit;
		uint8_t tok;

		key = (uint32_t)src[ip] | ((uint32_t)src[ip + 1] << 8) |
		      ((uint32_t)src[ip + 2] << 16) | ((uint32_t)src[ip + 3] << 24);
		slot = (key * 2654435761u) >> 20; /* 12-bit */
		ref = seen[slot];
		seen[slot] = (uint32_t)ip;
		if (ref != UINT32_MAX && ip > ref && ip - ref < 65536 &&
		    src[ref] == src[ip] && src[ref + 1] == src[ip + 1] &&
		    src[ref + 2] == src[ip + 2] && src[ref + 3] == src[ip + 3]) {
			ml = 4;
			while (ip + ml < n - 5 && src[ref + ml] == src[ip + ml])
				ml++;
			lit = ip - anchor;
			if (left < 1)
				return -1;
			tok = (uint8_t)(((lit < 15 ? lit : 15) << 4) |
					(ml - 4 < 15 ? (ml - 4) : 15));
			*out++ = tok;
			left--;
			if (lit >= 15)
				emit_ext(&out, &left, lit - 15);
			if (left < lit)
				return -1;
			memcpy(out, src + anchor, lit);
			out += lit;
			left -= lit;
			if (left < 2)
				return -1;
			*out++ = (uint8_t)((ip - ref) & 0xff);
			*out++ = (uint8_t)(((ip - ref) >> 8) & 0xff);
			left -= 2;
			if (ml - 4 >= 15)
				emit_ext(&out, &left, ml - 19);
			ip += ml;
			anchor = ip;
			continue;
		}
		ip++;
	}

	{
		size_t lit = n - anchor;
		if (left < 1)
			return -1;
		*out++ = (uint8_t)((lit < 15 ? lit : 15) << 4);
		left--;
		if (lit >= 15)
			emit_ext(&out, &left, lit - 15);
		if (left < lit)
			return -1;
		memcpy(out, src + anchor, lit);
		out += lit;
	}
	return (int)(out - dst);
}
