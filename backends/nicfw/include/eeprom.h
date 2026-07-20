#ifndef NICFW_EEPROM_H
#define NICFW_EEPROM_H

#include <stddef.h>
#include <stdint.h>

#define NF_EEPROM_SIZE       8192u
#define NF_IMAGE_MAGIC       "H3CP"
#define NF_IMAGE_VERSION     1

#define NF_POWER_VHF_OFFSET  0x1E00u
#define NF_POWER_UHF_OFFSET  0x1F00u
#define NF_POWER_TABLE_SIZE  256u
#define NF_POWER_VHF_MAGIC   0x57u
#define NF_POWER_UHF_MAGIC   0xD1u

enum nf_endian {
    NF_ENDIAN_LITTLE = 0, /* nicFW V2.0.x */
    NF_ENDIAN_BIG    = 1, /* nicFW V2.5.x */
};

struct nf_image {
    uint8_t     data[NF_EEPROM_SIZE];
    enum nf_endian endian;
};

void nf_image_init(struct nf_image *img);
enum nf_endian nf_image_guess_endian(const uint8_t *eeprom, size_t len);
int nf_image_save(const struct nf_image *img, const char *path);
int nf_image_load(struct nf_image *img, const char *path);

/* Power tables: docs require magic 0x57/0xD1; some live radios store blank tables. */
int nf_image_power_tables_documented(const struct nf_image *img);
int nf_image_power_tables_blank(const struct nf_image *img);
/* Copy VHF/UHF tables from src → dst when dst would lose non-blank content. Returns 1 if copied. */
int nf_image_preserve_power_tables(struct nf_image *dst, const struct nf_image *src);
/* Human-readable status into buf; returns 0 if documented magics present, 1 if blank, 2 if unexpected. */
int nf_image_power_tables_describe(const struct nf_image *img, char *buf, size_t buflen);

uint16_t nf_rd_u16(const uint8_t *p, enum nf_endian endian);
uint32_t nf_rd_u32(const uint8_t *p, enum nf_endian endian);
void nf_wr_u16(uint8_t *p, uint16_t v, enum nf_endian endian);
void nf_wr_u32(uint8_t *p, uint32_t v, enum nf_endian endian);

#endif /* NICFW_EEPROM_H */
