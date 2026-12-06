#ifndef RADIOFOUNDRY_CPS_FAST_H
#define RADIOFOUNDRY_CPS_FAST_H

#include "cps_backend.h"
#include "image.h"

#include <stddef.h>

/*
 * Fast codeplug over debug-link CODEPLUG (RadioFoundry cps-fast.md).
 * Same open-firmware image regions as qdmr UV380. Returns:
 *   0  success
 *   1  protocol unavailable — caller should use open-firmware CPS
 *  -1  hard failure
 */
int rf_cps_fast_probe(int fd);
int rf_cps_fast_read(int fd, struct ogd_image *img, cps_progress_fn cb,
		     void *ud);
int rf_cps_fast_write(int fd, const struct ogd_image *img, cps_progress_fn cb,
		      void *ud);

#endif /* RADIOFOUNDRY_CPS_FAST_H */
