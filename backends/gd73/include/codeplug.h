#ifndef GD73_CODEPLUG_H
#define GD73_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

int gd73_cp_list_channels(const struct gd73_image *img, struct cps_channel *out,
			  size_t cap);
int gd73_cp_get_channel(const struct gd73_image *img, int number,
			struct cps_channel *out);
int gd73_cp_put_channel(struct gd73_image *img, const struct cps_channel *in);

#endif /* GD73_CODEPLUG_H */
