#ifndef DM32UV_CODEPLUG_H
#define DM32UV_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define DM_CH_SIZE             0x30u
#define DM_CH_BANK0            0x00012000u
#define DM_CH_EXT_BANK0        0x00042000u
#define DM_CH_IN_BLOCK0        84u
#define DM_CH_PER_BLOCK        85u
#define DM_CH_MAX              4000u
#define DM_CH_EXT_PER_BLOCK    2047u

/* qdmr DM32UVCodeplug banks (virtual addresses) */
#define DM_CONTACT_INDEX       0x0000b000u
#define DM_GROUP_LIST_BANK     0x0000f000u
#define DM_SCAN_LIST_BANK      0x00011000u
#define DM_CONTACT_BANKS       0x00044000u
#define DM_ZONE_BANKS          0x0005c000u
#define DM_BLOCK_SIZE          0x1000u

#define DM_CONTACT_SIZE        0x18u
#define DM_CONTACTS_PER_BLOCK  170u
#define DM_NUM_CONTACTS        800u

#define DM_ZONE_SIZE           0x91u
#define DM_ZONES_PER_BLOCK     28u
#define DM_NUM_ZONES           250u
#define DM_ZONE_MEMBERS        64u
#define DM_ZONE_DATA_OFF       0x10u

#define DM_SCAN_SIZE           0x39u
#define DM_SCAN_DATA_OFF       0x01u
#define DM_NUM_SCAN            31u
#define DM_SCAN_MEMBERS        15u

#define DM_RXG_SIZE            0x6du
#define DM_RXG_DATA_OFF        0x11u
#define DM_NUM_RX_GROUPS       32u
#define DM_RXG_MEMBERS         32u

int dm_cp_list_channels(const struct dm_image *img, struct cps_channel *out,
			size_t cap);
int dm_cp_get_channel(const struct dm_image *img, int number,
		      struct cps_channel *out);
int dm_cp_put_channel(struct dm_image *img, const struct cps_channel *in);

int dm_cp_list_contacts(const struct dm_image *img, struct cps_contact *out,
			size_t cap);
int dm_cp_put_contact(struct dm_image *img, const struct cps_contact *in);

int dm_cp_list_zones(const struct dm_image *img, struct cps_zone *out,
		     size_t cap);
int dm_cp_get_zone(const struct dm_image *img, int number, struct cps_zone *out);
int dm_cp_put_zone(struct dm_image *img, const struct cps_zone *in);

int dm_cp_list_scan_lists(const struct dm_image *img, struct cps_scan_list *out,
			  size_t cap);
int dm_cp_put_scan_list(struct dm_image *img, const struct cps_scan_list *in);

int dm_cp_list_rx_groups(const struct dm_image *img, struct cps_rx_group *out,
			 size_t cap);
int dm_cp_put_rx_group(struct dm_image *img, const struct cps_rx_group *in);

#endif /* DM32UV_CODEPLUG_H */
