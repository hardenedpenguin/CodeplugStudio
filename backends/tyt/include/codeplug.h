#ifndef TYT_CODEPLUG_H
#define TYT_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

int tyt_cp_list_channels(const struct tyt_image *img, struct cps_channel *out, size_t cap);
int tyt_cp_get_channel(const struct tyt_image *img, int number, struct cps_channel *out);
int tyt_cp_put_channel(struct tyt_image *img, const struct cps_channel *in);

int tyt_cp_list_contacts(const struct tyt_image *img, struct cps_contact *out, size_t cap);
int tyt_cp_put_contact(struct tyt_image *img, const struct cps_contact *in);

int tyt_cp_list_zones(const struct tyt_image *img, struct cps_zone *out, size_t cap);
int tyt_cp_get_zone(const struct tyt_image *img, int number, struct cps_zone *out);
int tyt_cp_put_zone(struct tyt_image *img, const struct cps_zone *in);

int tyt_cp_list_scan_lists(const struct tyt_image *img, struct cps_scan_list *out, size_t cap);
int tyt_cp_put_scan_list(struct tyt_image *img, const struct cps_scan_list *in);

int tyt_cp_list_rx_groups(const struct tyt_image *img, struct cps_rx_group *out, size_t cap);
int tyt_cp_put_rx_group(struct tyt_image *img, const struct cps_rx_group *in);

int tyt_cp_list_radio_ids(const struct tyt_image *img, struct cps_radio_id *out, size_t cap);
int tyt_cp_put_radio_id(struct tyt_image *img, const struct cps_radio_id *in);

int tyt_cp_get_settings(const struct tyt_image *img, struct cps_settings *out);
int tyt_cp_put_settings(struct tyt_image *img, const struct cps_settings *in);

/* Ensure boot VFO A/B indices fall within the boot zone's A/B lists. */
void tyt_cp_clamp_boot_channels(struct tyt_image *img);

#endif /* TYT_CODEPLUG_H */
