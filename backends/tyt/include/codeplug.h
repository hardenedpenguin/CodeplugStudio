#ifndef TYT_CODEPLUG_H
#define TYT_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

int tyt_cp_list_channels(const struct tyt_image *img, struct cps_channel *out, size_t cap);
int tyt_cp_get_channel(const struct tyt_image *img, int number, struct cps_channel *out);
int tyt_cp_put_channel(struct tyt_image *img, const struct cps_channel *in);

int tyt_cp_list_contacts(const struct tyt_image *img, struct cps_contact *out, size_t cap);
int tyt_cp_put_contact(struct tyt_image *img, const struct cps_contact *in);

int tyt_cp_list_zones(const struct tyt_image *img, struct cps_zone *out, size_t cap);
int tyt_cp_get_zone(const struct tyt_image *img, int number, struct cps_zone *out);
int tyt_cp_put_zone(struct tyt_image *img, const struct cps_zone *in);

#endif /* TYT_CODEPLUG_H */
