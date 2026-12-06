#ifndef OPENGD77_CODEPLUG_H
#define OPENGD77_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define OGD_CHANNEL_SIZE      0x38u
#define OGD_CHANNEL_BANK_SIZE 0x1c10u
#define OGD_NUM_CHANNEL_BANKS 8
#define OGD_NUM_CHANNELS      1024

int ogd_cp_list_channels(const struct ogd_image *img, struct cps_channel *out,
			 size_t cap);
int ogd_cp_get_channel(const struct ogd_image *img, int number,
		       struct cps_channel *out);
int ogd_cp_put_channel(struct ogd_image *img, const struct cps_channel *in);

#endif /* OPENGD77_CODEPLUG_H */
