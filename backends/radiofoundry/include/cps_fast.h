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
 *
 * cps-fast regions are the UV380 openfw map; probe refuses other layouts.
 * Call rf_cps_fast_quiesce() before an openfw fallback write so a staged
 * commit is not still running.
 */
int rf_cps_fast_probe(int fd, enum ogd_layout layout);
int rf_cps_fast_read(int fd, struct ogd_image *img, uint32_t radio_type,
		     cps_progress_fn cb, void *ud);
int rf_cps_fast_write(int fd, const struct ogd_image *img, cps_progress_fn cb,
		      void *ud);
int rf_cps_fast_quiesce(int fd);

#endif /* RADIOFOUNDRY_CPS_FAST_H */
