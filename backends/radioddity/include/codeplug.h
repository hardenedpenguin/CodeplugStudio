#ifndef RADIODDITY_CODEPLUG_H
#define RADIODDITY_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define RD_CHANNEL_SIZE       0x38u
#define RD_CHANNEL_BANK_SIZE  0x1c10u
#define RD_NUM_CHANNEL_BANKS  8
#define RD_NUM_CHANNELS       1024
#define RD_ADDR_CHANNEL_BANK0 0x003780u
#define RD_ADDR_CHANNEL_BANK1 0x00b1b0u

int rd_cp_list_channels(const struct rd_image *img, struct cps_channel *out,
			size_t cap);
int rd_cp_get_channel(const struct rd_image *img, int number,
		      struct cps_channel *out);
int rd_cp_put_channel(struct rd_image *img, const struct cps_channel *in);

#endif /* RADIODDITY_CODEPLUG_H */
