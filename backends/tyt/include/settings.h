#ifndef TYT_SETTINGS_H
#define TYT_SETTINGS_H

#include "cps_backend.h"
#include "image.h"

/* Map full UV380/MD-380 general-settings block ↔ cps_settings (TYT fields). */
int tyt_settings_from_image(const struct tyt_image *img, struct cps_settings *out);
int tyt_settings_to_image(struct tyt_image *img, const struct cps_settings *in);

#endif /* TYT_SETTINGS_H */
