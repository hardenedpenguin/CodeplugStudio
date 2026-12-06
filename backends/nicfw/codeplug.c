#include "codeplug.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int block_is_empty(const uint8_t block[32])
{
    for (int i = 0; i < 32; i++) {
        if (block[i] != 0xff)
            return 0;
    }
    return 1;
}

static void groups_from_bytes(uint8_t g0, uint8_t g1, char out[5])
{
    static const char map[] = " ABCDEFGHIJKLMNO";
    out[0] = map[g0 & 0x0f];
    out[1] = map[(g0 >> 4) & 0x0f];
    out[2] = map[g1 & 0x0f];
    out[3] = map[(g1 >> 4) & 0x0f];
    out[4] = '\0';
}

static uint8_t group_nibble(char c)
{
    if (c == '0' || c == ' ' || c == '\0')
        return 0;
    c = (char)toupper((unsigned char)c);
    if (c >= 'A' && c <= 'O')
        return (uint8_t)(c - 'A' + 1);
    return 0;
}

static void groups_to_bytes(const char groups[5], uint8_t *g0, uint8_t *g1)
{
    *g0 = (uint8_t)(group_nibble(groups[0]) | (group_nibble(groups[1]) << 4));
    *g1 = (uint8_t)(group_nibble(groups[2]) | (group_nibble(groups[3]) << 4));
}

static size_t channel_offset(int number)
{
    if (number == 0)
        return 0x0000u;
    if (number == -1)
        return 0x0020u;
    return 0x0040u + (size_t)(number - 1) * 32u;
}

int nf_channel_decode(const uint8_t block[32], enum nf_endian endian,
                      struct nf_channel *ch)
{
    memset(ch, 0, sizeof(*ch));
    ch->empty = block_is_empty(block);
    if (ch->empty)
        return 0;

    ch->rx_hz = nf_rd_u32(block + 0, endian) * 10u;
    ch->tx_hz = nf_rd_u32(block + 4, endian) * 10u;
    ch->rx_tone = nf_rd_u16(block + 8, endian);
    ch->tx_tone = nf_rd_u16(block + 10, endian);
    ch->tx_power = block[12];
    groups_from_bytes(block[13], block[14], ch->groups);

    uint8_t flags = block[15];
    ch->flags_raw = flags;
    ch->bandwidth = flags & 1;
    ch->modulation = (flags >> 1) & 3;

    size_t n = 0;
    for (; n < 12 && block[20 + n] != '\0' && block[20 + n] != 0xff; n++)
        ch->name[n] = (char)block[20 + n];
    ch->name[n] = '\0';
    return 0;
}

int nf_channel_encode(const struct nf_channel *ch, enum nf_endian endian,
                      uint8_t block[32])
{
    if (ch->empty) {
        memset(block, 0xff, 32);
        return 0;
    }

    memset(block, 0xff, 32);

    nf_wr_u32(block + 0, ch->rx_hz / 10u, endian);
    nf_wr_u32(block + 4, ch->tx_hz / 10u, endian);
    nf_wr_u16(block + 8, ch->rx_tone, endian);
    nf_wr_u16(block + 10, ch->tx_tone, endian);
    block[12] = ch->tx_power;

    uint8_t g0 = 0, g1 = 0;
    groups_to_bytes(ch->groups, &g0, &g1);
    block[13] = g0;
    block[14] = g1;

    uint8_t flags = ch->flags_raw ? ch->flags_raw : 0xf8;
    flags = (uint8_t)((flags & 0xf8) | ((ch->modulation & 3) << 1) | (ch->bandwidth & 1));
    block[15] = flags;

    block[16] = block[17] = block[18] = block[19] = 0xff;

    size_t n = 0;
    while (n < 12 && ch->name[n] != '\0')
        n++;
    memcpy(block + 20, ch->name, n);
    if (n < 12)
        block[20 + n] = '\0';
    return 0;
}

int nf_channel_from_image(const struct nf_image *img, int number, struct nf_channel *ch)
{
    if (number < -1 || number > NF_NUM_CHANNELS)
        return -1;
    if (nf_channel_decode(img->data + channel_offset(number), img->endian, ch) != 0)
        return -1;
    ch->number = number;
    return 0;
}

/*
 * Compare decoded channel fields only.
 * Structure padding and unmodeled image bytes are not compared.
 */
static int nf_channel_fields_equal(const struct nf_channel *a,
                                   const struct nf_channel *b)
{
    return a->number == b->number
        && a->empty == b->empty
        && strcmp(a->name, b->name) == 0
        && a->rx_hz == b->rx_hz
        && a->tx_hz == b->tx_hz
        && a->rx_tone == b->rx_tone
        && a->tx_tone == b->tx_tone
        && a->tx_power == b->tx_power
        && a->modulation == b->modulation
        && a->bandwidth == b->bandwidth
        && strcmp(a->groups, b->groups) == 0
        && a->flags_raw == b->flags_raw;
}

int nf_channel_to_image(struct nf_image *img, const struct nf_channel *ch)
{
    uint8_t *block;
    struct nf_channel existing;

    if (!img || !ch || ch->number < -1 || ch->number > NF_NUM_CHANNELS)
        return -1;
    block = img->data + channel_offset(ch->number);

    /*
     * Preserve the complete original record when none of its
     * decoded fields has changed (padding / reserved bytes survive).
     */
    if (nf_channel_decode(block, img->endian, &existing) == 0) {
        existing.number = ch->number;
        if (nf_channel_fields_equal(&existing, ch))
            return 0;
    }

    return nf_channel_encode(ch, img->endian, block);
}

void nf_tone_format(uint16_t word, char *buf, size_t buflen)
{
    if (!buf || buflen == 0)
        return;
    if (word == 0) {
        snprintf(buf, buflen, "off");
        return;
    }
    if (word <= 3000) {
        unsigned whole = word / 10;
        unsigned frac = word % 10;
        snprintf(buf, buflen, "%u.%u", whole, frac);
        return;
    }
    if (word & 0x8000u) {
        unsigned code = word & 0x1ffu;
        const char *pol = (word & 0x4000u) ? "I" : "N";
        snprintf(buf, buflen, "DCS %03u %s", code, pol);
        return;
    }
    snprintf(buf, buflen, "0x%04x", word);
}

void nf_power_format(uint8_t power, uint8_t max_setting, char *buf, size_t buflen)
{
    if (!buf || buflen == 0)
        return;
    if (power == 0) {
        snprintf(buf, buflen, "N/T");
        return;
    }
    unsigned max = max_setting ? max_setting : 150u;
    if (max > 255u)
        max = 255u;
    unsigned low = max / 4u;
    if (low < 1u)
        low = 1u;
    unsigned mid = max / 2u;
    if (mid < 1u)
        mid = 1u;
    unsigned high = (max * 3u) / 4u;
    if (high < 1u)
        high = 1u;

    if (power + 2u >= low && power <= low + 2u)
        snprintf(buf, buflen, "Low (%u)", low);
    else if (power + 2u >= mid && power <= mid + 2u)
        snprintf(buf, buflen, "Mid (%u)", mid);
    else if (power + 2u >= high && power <= high + 2u)
        snprintf(buf, buflen, "High (%u)", high);
    else if (power + 2u >= max && power <= max + 2u)
        snprintf(buf, buflen, "Max (%u)", max);
    else
        snprintf(buf, buflen, "%u", power);
}

int nf_codeplug_list_channels(const struct nf_image *img,
                              struct nf_channel *out, size_t out_cap)
{
    size_t n = 0;
    for (int i = 1; i <= NF_NUM_CHANNELS && n < out_cap; i++) {
        struct nf_channel ch = { .number = i };
        if (nf_channel_from_image(img, i, &ch) != 0)
            return -1;
        if (!ch.empty)
            out[n++] = ch;
    }
    return (int)n;
}
