#ifndef DR1801UV_CODEPLUG_H
#define DR1801UV_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

/* qdmr DR1801UVCodeplug::Offset / element sizes. */
#define DR_ADDR_ZONE_BANK     0x00418u
#define DR_ZONE_BANK_SIZE     0x3cf8u
#define DR_ZONE_SIZE          0x68u
#define DR_ZONE_MEMBERS       32
#define DR_NUM_ZONES          150
#define DR_ZONE_DATA_OFF      0x08u

#define DR_ADDR_CONTACT_BANK  0x04334u
#define DR_CONTACT_BANK_SIZE  0x6004u
#define DR_CONTACT_SIZE       0x18u
#define DR_CONTACT_DATA_OFF   0x04u
#define DR_NUM_CONTACTS       1024

#define DR_ADDR_SCAN_BANK     0x0a338u
#define DR_SCAN_BANK_SIZE     0x324u
#define DR_SCAN_SIZE          0x50u
#define DR_SCAN_MEMBERS       16
#define DR_NUM_SCAN           10
#define DR_SCAN_DATA_OFF      0x04u

#define DR_ADDR_RXG_BANK      0x1c6dcu
#define DR_RXG_BANK_SIZE      0x1104u
#define DR_RXG_SIZE           0x44u
#define DR_RXG_MEMBERS        10
#define DR_NUM_RX_GROUPS      64
#define DR_RXG_DATA_OFF       0x04u

int dr_cp_list_channels(const struct dr_image *img, struct cps_channel *out,
			size_t cap);
int dr_cp_get_channel(const struct dr_image *img, int number,
		      struct cps_channel *out);
int dr_cp_put_channel(struct dr_image *img, const struct cps_channel *in);

int dr_cp_list_contacts(const struct dr_image *img, struct cps_contact *out,
			size_t cap);
int dr_cp_put_contact(struct dr_image *img, const struct cps_contact *in);

int dr_cp_list_zones(const struct dr_image *img, struct cps_zone *out,
		     size_t cap);
int dr_cp_get_zone(const struct dr_image *img, int number, struct cps_zone *out);
int dr_cp_put_zone(struct dr_image *img, const struct cps_zone *in);

int dr_cp_list_scan_lists(const struct dr_image *img, struct cps_scan_list *out,
			  size_t cap);
int dr_cp_put_scan_list(struct dr_image *img, const struct cps_scan_list *in);

int dr_cp_list_rx_groups(const struct dr_image *img, struct cps_rx_group *out,
			 size_t cap);
int dr_cp_put_rx_group(struct dr_image *img, const struct cps_rx_group *in);

#endif /* DR1801UV_CODEPLUG_H */
