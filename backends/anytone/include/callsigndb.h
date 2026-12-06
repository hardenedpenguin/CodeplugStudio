#ifndef ANYTONE_CALLSIGNDB_H
#define ANYTONE_CALLSIGNDB_H

#include "cps_userdb.h"
#include "image.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Encode users into a sparse AnyTone callsign-DB image for model (Identify string).
 * Returns 0 on success. Image must be initialized empty; caller frees. */
int at_callsigndb_encode(struct at_image *img, const char *model,
			 const struct cps_user *users, size_t nusers);

/* Max entries the radio layout can hold for this model (0 if unsupported). */
size_t at_callsigndb_max_entries(const char *model);

#ifdef __cplusplus
}
#endif

#endif /* ANYTONE_CALLSIGNDB_H */
