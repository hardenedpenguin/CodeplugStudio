#ifndef OPENGD77_CODEPLUG_H
#define OPENGD77_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

#define OGD_CHANNEL_SIZE      0x38u
#define OGD_CHANNEL_BANK_SIZE 0x1c10u
#define OGD_NUM_CHANNEL_BANKS 8
#define OGD_NUM_CHANNELS      1024

/* Zones — OpenGD77BaseCodeplug::ZoneBankElement (68 × 0xb0, 80 members). */
#define OGD_ADDR_ZONE_BANK    0x008010u
#define OGD_ZONE_BANK_SIZE    0x2ee0u /* 0x20 + 68*0xb0 */
#define OGD_ZONE_SIZE         0xb0u
#define OGD_ZONE_MEMBERS      80
#define OGD_NUM_ZONES         68
#define OGD_ZONE_BITMAP_OFF   0x00u
#define OGD_ZONE_DATA_OFF     0x20u

/* Contacts — 1024 × 0x18; FLASH address remapped per layout. */
#define OGD_CONTACT_SIZE      0x18u
#define OGD_NUM_CONTACTS      1024
#define OGD_ADDR_CONTACTS_GD77  0x087620u
#define OGD_ADDR_CONTACTS_UV380 0x0a7620u

/* Scan lists — GD-77-style bank in EEPROM/FLASH seg0 @0x1790 (64 × 0x58). */
#define OGD_ADDR_SCAN         0x001790u
#define OGD_SCAN_BANK_SIZE    0x1640u
#define OGD_SCAN_SIZE         0x58u
#define OGD_SCAN_MEMBERS      32
#define OGD_NUM_SCAN          64
#define OGD_SCAN_BYMAP_OFF    0x00u
#define OGD_SCAN_DATA_OFF     0x40u

/* RX groups — OpenGD77Base GroupListBankElement (76 × 0x50). */
#define OGD_RXG_BANK_SIZE     0x1840u
#define OGD_RXG_SIZE          0x50u
#define OGD_RXG_MEMBERS       32
#define OGD_NUM_RX_GROUPS     76
#define OGD_RXG_COUNT_OFF     0x00u
#define OGD_RXG_DATA_OFF      0x80u
#define OGD_ADDR_RXG_GD77     0x08d620u
#define OGD_ADDR_RXG_UV380    0x0ad620u

int ogd_cp_list_channels(const struct ogd_image *img, struct cps_channel *out,
			 size_t cap);
int ogd_cp_get_channel(const struct ogd_image *img, int number,
		       struct cps_channel *out);
int ogd_cp_put_channel(struct ogd_image *img, const struct cps_channel *in);

int ogd_cp_list_contacts(const struct ogd_image *img, struct cps_contact *out,
			 size_t cap);
int ogd_cp_put_contact(struct ogd_image *img, const struct cps_contact *in);

int ogd_cp_list_zones(const struct ogd_image *img, struct cps_zone *out,
		      size_t cap);
int ogd_cp_get_zone(const struct ogd_image *img, int number,
		    struct cps_zone *out);
int ogd_cp_put_zone(struct ogd_image *img, const struct cps_zone *in);

int ogd_cp_list_scan_lists(const struct ogd_image *img, struct cps_scan_list *out,
			   size_t cap);
int ogd_cp_put_scan_list(struct ogd_image *img, const struct cps_scan_list *in);

int ogd_cp_list_rx_groups(const struct ogd_image *img, struct cps_rx_group *out,
			  size_t cap);
int ogd_cp_put_rx_group(struct ogd_image *img, const struct cps_rx_group *in);

/* Single DMR ID + callsign at EEPROM 0x00E0 (open-firmware general settings). */
int ogd_cp_list_radio_ids(const struct ogd_image *img, struct cps_radio_id *out,
			  size_t cap);
int ogd_cp_put_radio_id(struct ogd_image *img, const struct cps_radio_id *in);

#endif /* OPENGD77_CODEPLUG_H */
