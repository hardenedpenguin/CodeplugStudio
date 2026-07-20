#ifndef NICFW_JSON_IO_H
#define NICFW_JSON_IO_H

#include "eeprom.h"

/* Returns malloc'd JSON string (caller frees), or NULL on error. */
char *nf_codeplug_to_json(const struct nf_image *img);

/*
 * Parse JSON into image. Starts from blank 0xff image unless base is non-NULL.
 * If base has non-blank power tables and the result would lose them, base tables
 * are restored. On success, *warning may be set to a static string (do not free).
 */
int nf_codeplug_from_json(struct nf_image *img, const char *json,
                          const struct nf_image *base, const char **warning);

#endif /* NICFW_JSON_IO_H */
