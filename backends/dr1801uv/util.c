#include "util.h"

#include <string.h>

void dr_read_ascii(const uint8_t *p, size_t n, char *out, size_t out_sz)
{
	size_t o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (size_t i = 0; i < n && o + 1 < out_sz; i++) {
		char c = (char)p[i];
		if (c == '\0')
			break;
		if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7e)
			c = '?';
		out[o++] = c;
	}
	out[o] = '\0';
}

void dr_write_ascii(uint8_t *p, size_t n, const char *name)
{
	size_t i = 0;
	memset(p, 0, n);
	if (!name)
		return;
	for (; name[i] && i < n; i++)
		p[i] = (uint8_t)name[i];
}

uint16_t dr_decode_tone(uint16_t code, uint8_t type)
{
	if (type == 1)
		return code; /* already 0.1 Hz */
	return 0; /* DCS / none not modeled */
}

void dr_encode_tone(uint16_t *code, uint8_t *type, uint16_t tenth_hz)
{
	if (!code || !type)
		return;
	if (tenth_hz == 0) {
		*code = 0;
		*type = 0;
		return;
	}
	*code = tenth_hz;
	*type = 1;
}
