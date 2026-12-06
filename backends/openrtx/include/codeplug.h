#ifndef ORX_CODEPLUG_H
#define ORX_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#include <stddef.h>

#define ORX_MAGIC 0x43585452ull /* "RTXC" little-endian u64 */
#define ORX_HDR_SIZE 88
#define ORX_CONTACT_SIZE 39
#define ORX_CHANNEL_SIZE 94
#define ORX_STR_SIZE 32

#define ORX_MODE_NONE 0
#define ORX_MODE_FM 1
#define ORX_MODE_DMR 2
#define ORX_MODE_M17 3

int orx_image_valid(const struct orx_image *img);
int orx_list_channels(const struct orx_image *img, struct cps_channel *out,
		      size_t cap);
int orx_get_channel(const struct orx_image *img, int number,
		    struct cps_channel *out);
int orx_put_channel(struct orx_image *img, const struct cps_channel *in);
int orx_list_contacts(const struct orx_image *img, struct cps_contact *out,
		      size_t cap);
int orx_put_contact(struct orx_image *img, const struct cps_contact *in);
int orx_list_zones(const struct orx_image *img, struct cps_zone *out, size_t cap);
int orx_get_zone(const struct orx_image *img, int number, struct cps_zone *out);
int orx_put_zone(struct orx_image *img, const struct cps_zone *in);
int orx_get_settings(const struct orx_image *img, struct cps_settings *out);
int orx_put_settings(struct orx_image *img, const struct cps_settings *in);

#endif
