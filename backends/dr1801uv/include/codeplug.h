#ifndef DR1801UV_CODEPLUG_H
#define DR1801UV_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

int dr_cp_list_channels(const struct dr_image *img, struct cps_channel *out,
			size_t cap);
int dr_cp_get_channel(const struct dr_image *img, int number,
		      struct cps_channel *out);
int dr_cp_put_channel(struct dr_image *img, const struct cps_channel *in);

#endif /* DR1801UV_CODEPLUG_H */
