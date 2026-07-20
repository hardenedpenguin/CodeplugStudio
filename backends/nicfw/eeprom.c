#include "eeprom.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#define NF_SETTINGS_OFFSET 0x1900u
#define NF_SETTINGS_MAGIC_BE 0xD82Fu
#define NF_SETTINGS_MAGIC_LE 0x2FD8u

uint16_t nf_rd_u16(const uint8_t *p, enum nf_endian endian)
{
    if (endian == NF_ENDIAN_BIG)
        return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

uint32_t nf_rd_u32(const uint8_t *p, enum nf_endian endian)
{
    if (endian == NF_ENDIAN_BIG)
        return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
               ((uint32_t)p[2] << 8) | p[3];
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void nf_wr_u16(uint8_t *p, uint16_t v, enum nf_endian endian)
{
    if (endian == NF_ENDIAN_BIG) {
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)v;
    } else {
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
    }
}

void nf_wr_u32(uint8_t *p, uint32_t v, enum nf_endian endian)
{
    if (endian == NF_ENDIAN_BIG) {
        p[0] = (uint8_t)(v >> 24);
        p[1] = (uint8_t)(v >> 16);
        p[2] = (uint8_t)(v >> 8);
        p[3] = (uint8_t)v;
    } else {
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
        p[2] = (uint8_t)(v >> 16);
        p[3] = (uint8_t)(v >> 24);
    }
}

void nf_image_init(struct nf_image *img)
{
    memset(img, 0, sizeof(*img));
    img->endian = NF_ENDIAN_BIG;
    memset(img->data, 0xff, sizeof(img->data));
}

enum nf_endian nf_image_guess_endian(const uint8_t *eeprom, size_t len)
{
    if (len < NF_SETTINGS_OFFSET + 2)
        return NF_ENDIAN_BIG;

    uint16_t be = (uint16_t)((eeprom[NF_SETTINGS_OFFSET] << 8) |
                            eeprom[NF_SETTINGS_OFFSET + 1]);
    uint16_t le = (uint16_t)(eeprom[NF_SETTINGS_OFFSET] |
                            (eeprom[NF_SETTINGS_OFFSET + 1] << 8));

    if (be == NF_SETTINGS_MAGIC_BE)
        return NF_ENDIAN_BIG;
    if (le == NF_SETTINGS_MAGIC_BE)
        return NF_ENDIAN_LITTLE;
    if (be == NF_SETTINGS_MAGIC_LE)
        return NF_ENDIAN_LITTLE;
    return NF_ENDIAN_BIG;
}

#pragma pack(push, 1)
struct nf_image_header {
    char magic[4];
    uint8_t version;
    uint8_t endian;
    uint8_t reserved[2];
    uint32_t size;
};
#pragma pack(pop)

int nf_image_save(const struct nf_image *img, const char *path)
{
    struct nf_image_header hdr;
    memcpy(hdr.magic, NF_IMAGE_MAGIC, 4);
    hdr.version = NF_IMAGE_VERSION;
    hdr.endian = (uint8_t)img->endian;
    hdr.reserved[0] = hdr.reserved[1] = 0;
    hdr.size = NF_EEPROM_SIZE;

    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;

    if (fwrite(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        fwrite(img->data, 1, sizeof(img->data), f) != sizeof(img->data)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

int nf_image_load(struct nf_image *img, const char *path)
{
    struct nf_image_header hdr;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;

    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return -1;
    }

    if (memcmp(hdr.magic, NF_IMAGE_MAGIC, 4) != 0) {
        rewind(f);
        if (fread(img->data, 1, sizeof(img->data), f) != sizeof(img->data)) {
            fclose(f);
            return -1;
        }
        img->endian = nf_image_guess_endian(img->data, sizeof(img->data));
        fclose(f);
        return 0;
    }

    if (hdr.version != NF_IMAGE_VERSION || hdr.size != NF_EEPROM_SIZE) {
        fclose(f);
        errno = EINVAL;
        return -1;
    }

    if (fread(img->data, 1, sizeof(img->data), f) != sizeof(img->data)) {
        fclose(f);
        return -1;
    }

    img->endian = hdr.endian <= NF_ENDIAN_BIG ? (enum nf_endian)hdr.endian
                                              : nf_image_guess_endian(img->data, sizeof(img->data));
    fclose(f);
    return 0;
}

static int region_blank(const uint8_t *p, size_t n)
{
    int all0 = 1, allff = 1;
    for (size_t i = 0; i < n; i++) {
        if (p[i] != 0)
            all0 = 0;
        if (p[i] != 0xff)
            allff = 0;
        if (!all0 && !allff)
            return 0;
    }
    return 1;
}

int nf_image_power_tables_documented(const struct nf_image *img)
{
    return img->data[NF_POWER_VHF_OFFSET] == NF_POWER_VHF_MAGIC &&
           img->data[NF_POWER_UHF_OFFSET] == NF_POWER_UHF_MAGIC;
}

int nf_image_power_tables_blank(const struct nf_image *img)
{
    return region_blank(img->data + NF_POWER_VHF_OFFSET, NF_POWER_TABLE_SIZE) &&
           region_blank(img->data + NF_POWER_UHF_OFFSET, NF_POWER_TABLE_SIZE);
}

int nf_image_preserve_power_tables(struct nf_image *dst, const struct nf_image *src)
{
    if (!dst || !src)
        return 0;

    int src_has = nf_image_power_tables_documented(src) ||
                  !nf_image_power_tables_blank(src);
    int dst_ok = nf_image_power_tables_documented(dst) ||
                 !nf_image_power_tables_blank(dst);

    if (!src_has || dst_ok)
        return 0;

    memcpy(dst->data + NF_POWER_VHF_OFFSET,
           src->data + NF_POWER_VHF_OFFSET, NF_POWER_TABLE_SIZE);
    memcpy(dst->data + NF_POWER_UHF_OFFSET,
           src->data + NF_POWER_UHF_OFFSET, NF_POWER_TABLE_SIZE);
    return 1;
}

int nf_image_power_tables_describe(const struct nf_image *img, char *buf, size_t buflen)
{
    uint8_t vm = img->data[NF_POWER_VHF_OFFSET];
    uint8_t um = img->data[NF_POWER_UHF_OFFSET];
    if (nf_image_power_tables_documented(img)) {
        snprintf(buf, buflen, "power tables OK (VHF magic 0x%02x, UHF magic 0x%02x)",
                 vm, um);
        return 0;
    }
    if (nf_image_power_tables_blank(img)) {
        snprintf(buf, buflen,
                 "power tables blank (VHF/UHF magic 0x%02x/0x%02x; docs expect 0x%02x/0x%02x)",
                 vm, um, NF_POWER_VHF_MAGIC, NF_POWER_UHF_MAGIC);
        return 1;
    }
    snprintf(buf, buflen,
             "power tables unexpected (VHF/UHF magic 0x%02x/0x%02x; docs expect 0x%02x/0x%02x)",
             vm, um, NF_POWER_VHF_MAGIC, NF_POWER_UHF_MAGIC);
    return 2;
}
