#ifndef DM32UV_CODEPLUG_H
#define DM32UV_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define DM_CH_SIZE             0x30u
#define DM_CH_BANK0            0x00012000u
#define DM_CH_EXT_BANK0        0x00042000u
#define DM_CH_IN_BLOCK0        84u
#define DM_CH_PER_BLOCK        85u
#define DM_CH_MAX              4000u
#define DM_CH_EXT_PER_BLOCK    2047u

int dm_cp_list_channels(const struct dm_image *img, struct cps_channel *out,
			size_t cap);
int dm_cp_get_channel(const struct dm_image *img, int number,
		      struct cps_channel *out);
int dm_cp_put_channel(struct dm_image *img, const struct cps_channel *in);

#endif /* DM32UV_CODEPLUG_H */
