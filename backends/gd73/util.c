#include "util.h"

#include <string.h>

/* CTCSS table matching qdmr gd73_codeplug.cc (Hz*10). */
static const uint16_t GD_CTCSS[] = {
	625,  670,  693,  719,  744,  770,  797,  825,  854,  885,  915,  948,
	974,  1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273, 1318, 1365, 1413,
	1462, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
	1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336,
	2418, 2503, 2541
};
#define GD_NCTCSS ((int)(sizeof(GD_CTCSS) / sizeof(GD_CTCSS[0])))

void gd_read_unicode(const uint8_t *p, size_t nchars, char *out, size_t out_sz)
{
	size_t o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (size_t i = 0; i < nchars && o + 1 < out_sz; i++) {
		uint16_t ch = gd_u16_le(p + i * 2);
		if (ch == 0)
			break;
		if (ch < 0x80)
			out[o++] = (char)ch;
		else
			out[o++] = '?';
	}
	out[o] = '\0';
}

void gd_write_unicode(uint8_t *p, size_t nchars, const char *name)
{
	size_t i = 0;
	memset(p, 0, nchars * 2);
	if (!name)
		return;
	for (; name[i] && i < nchars; i++)
		gd_put_u16_le(p + i * 2, (uint16_t)(uint8_t)name[i]);
}

uint16_t gd_decode_tone(const uint8_t *raw)
{
	int mode = raw[0];
	int ctcss = raw[1];

	if (mode == 0)
		return 0;
	if (mode == 1) {
		if (ctcss < 0 || ctcss >= GD_NCTCSS)
			return 0;
		return GD_CTCSS[ctcss];
	}
	/* DCS not modeled in cps_channel */
	return 0;
}

void gd_encode_tone(uint8_t *raw, uint16_t tenth_hz)
{
	int best = -1;
	unsigned best_diff = 0xffffffffu;

	raw[0] = 0;
	raw[1] = 0;
	raw[2] = 0;
	if (tenth_hz == 0)
		return;
	for (int i = 0; i < GD_NCTCSS; i++) {
		unsigned d = tenth_hz > GD_CTCSS[i] ? tenth_hz - GD_CTCSS[i]
						    : GD_CTCSS[i] - tenth_hz;
		if (d < best_diff) {
			best_diff = d;
			best = i;
		}
	}
	if (best < 0)
		return;
	raw[0] = 1;
	raw[1] = (uint8_t)best;
}
