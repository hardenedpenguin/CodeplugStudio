#ifndef NICFW_CODEPLUG_H
#define NICFW_CODEPLUG_H

#include <stddef.h>
#include <stdint.h>

#include "eeprom.h"

#define NF_NUM_CHANNELS 198

struct nf_channel {
    int      number;          /* 1..198, 0 = VFO A, -1 = VFO B */
    char     name[13];
    uint32_t rx_hz;
    uint32_t tx_hz;
    uint16_t rx_tone;
    uint16_t tx_tone;
    uint8_t  tx_power;
    char     groups[5];       /* up to 4 letters A-O or '0' */
    int      modulation;      /* 0 Auto, 1 FM, 2 AM, 3 USB */
    int      bandwidth;       /* 0 wide, 1 narrow */
    uint8_t  flags_raw;       /* full flags byte; bits 3–7 preserved on encode */
    int      empty;
};

int nf_channel_decode(const uint8_t block[32], enum nf_endian endian,
                      struct nf_channel *ch);
int nf_channel_encode(const struct nf_channel *ch, enum nf_endian endian,
                      uint8_t block[32]);

/* number: 0 = VFO A, -1 = VFO B, 1..198 = memory */
int nf_channel_from_image(const struct nf_image *img, int number, struct nf_channel *ch);
int nf_channel_to_image(struct nf_image *img, const struct nf_channel *ch);

/* Format rx/tx tone word into buf (e.g. "100.0", "DCS 023 N", "off"). */
void nf_tone_format(uint16_t word, char *buf, size_t buflen);

/* Format tx power: "N/T", "Mid (75)", or bare "170". max_setting from calib (0→150). */
void nf_power_format(uint8_t power, uint8_t max_setting, char *buf, size_t buflen);

int nf_codeplug_list_channels(const struct nf_image *img,
                              struct nf_channel *out, size_t out_cap);

#endif /* NICFW_CODEPLUG_H */
