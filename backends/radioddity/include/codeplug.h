#ifndef RADIODDITY_CODEPLUG_H
#define RADIODDITY_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define RD_CHANNEL_SIZE       0x38u
#define RD_CHANNEL_BANK_SIZE  0x1c10u
#define RD_NUM_CHANNEL_BANKS  8
#define RD_NUM_CHANNELS       1024
#define RD_ADDR_CHANNEL_BANK0 0x003780u
#define RD_ADDR_CHANNEL_BANK1 0x00b1b0u

/* Shared zone bank (qdmr RadioddityCodeplug::ZoneBankElement). */
#define RD_ADDR_ZONE_BANK     0x008010u
#define RD_ZONE_BANK_SIZE     0x2f00u
#define RD_ZONE_SIZE          0x30u
#define RD_ZONE_MEMBERS       16
#define RD_NUM_ZONES          250
#define RD_ZONE_BITMAP_OFF    0x00u
#define RD_ZONE_DATA_OFF      0x20u

/* Contacts: GD-77 @0x17620 (1024); RD-5R @0x1788 (256). Size 0x18. */
#define RD_CONTACT_SIZE       0x18u
#define RD_ADDR_CONTACTS_GD77 0x017620u
#define RD_ADDR_CONTACTS_RD5R 0x001788u
#define RD_NUM_CONTACTS_GD77  1024
#define RD_NUM_CONTACTS_RD5R  256

/* Scan lists: GD-77 @0x1790 (64); RD-5R @0x17620 (250). Element 0x58. */
#define RD_SCAN_SIZE          0x58u
#define RD_SCAN_MEMBERS       32
#define RD_SCAN_BYMAP_OFF     0x00u
#define RD_SCAN_DATA_OFF      0x40u
#define RD_ADDR_SCAN_GD77     0x001790u
#define RD_ADDR_SCAN_RD5R     0x017620u
#define RD_SCAN_BANK_GD77     0x1640u
#define RD_SCAN_BANK_RD5R     0x56f0u
#define RD_NUM_SCAN_GD77      64
#define RD_NUM_SCAN_RD5R      250

/* RX groups @0x1d620 both; GD-77 element 0x50 (32 members), RD-5R 0x30 (16). */
#define RD_ADDR_RXG_BANK      0x01d620u
#define RD_RXG_COUNT_OFF      0x00u
#define RD_RXG_DATA_OFF       0x80u
#define RD_NUM_RX_GROUPS      64
#define RD_RXG_SIZE_GD77      0x50u
#define RD_RXG_SIZE_RD5R      0x30u
#define RD_RXG_MEMBERS_GD77   32
#define RD_RXG_MEMBERS_RD5R   16
#define RD_RXG_BANK_GD77      0x1480u
#define RD_RXG_BANK_RD5R      0x0c80u

int rd_cp_list_channels(const struct rd_image *img, struct cps_channel *out,
			size_t cap);
int rd_cp_get_channel(const struct rd_image *img, int number,
		      struct cps_channel *out);
int rd_cp_put_channel(struct rd_image *img, const struct cps_channel *in);

int rd_cp_list_contacts(const struct rd_image *img, struct cps_contact *out,
			size_t cap);
int rd_cp_put_contact(struct rd_image *img, const struct cps_contact *in);

int rd_cp_list_zones(const struct rd_image *img, struct cps_zone *out,
		     size_t cap);
int rd_cp_get_zone(const struct rd_image *img, int number, struct cps_zone *out);
int rd_cp_put_zone(struct rd_image *img, const struct cps_zone *in);

int rd_cp_list_scan_lists(const struct rd_image *img, struct cps_scan_list *out,
			  size_t cap);
int rd_cp_put_scan_list(struct rd_image *img, const struct cps_scan_list *in);

int rd_cp_list_rx_groups(const struct rd_image *img, struct cps_rx_group *out,
			 size_t cap);
int rd_cp_put_rx_group(struct rd_image *img, const struct cps_rx_group *in);

#endif /* RADIODDITY_CODEPLUG_H */
