#ifndef GD73_CODEPLUG_H
#define GD73_CODEPLUG_H

#include "cps_backend.h"
#include "image.h"

/* qdmr GD73Codeplug::Offset / element sizes. */
#define GD73_ADDR_ZONE_BANK   0x0010bu
#define GD73_ZONE_BANK_SIZE   0x0c41u
#define GD73_ZONE_SIZE        0x31u
#define GD73_ZONE_MEMBERS     16
#define GD73_NUM_ZONES        64

#define GD73_ADDR_CONTACTS    0x125ffu
#define GD73_CONTACT_BANK_SIZE 0x9c02u
#define GD73_CONTACT_SIZE     0x25u
#define GD73_CONTACT_DATA_OFF 0x0802u
#define GD73_NUM_CONTACTS     1024

#define GD73_ADDR_RXG_BANK    0x1c201u
#define GD73_RXG_BANK_SIZE    0x510fu
#define GD73_RXG_SIZE         0x53u
#define GD73_RXG_MEMBERS      33
#define GD73_NUM_RX_GROUPS    250

#define GD73_ADDR_SCAN_BANK   0x21310u
#define GD73_SCAN_BANK_SIZE   0x601u
#define GD73_SCAN_SIZE        0x5fu
#define GD73_SCAN_MEMBERS     32
#define GD73_SCAN_DATA_OFF    0x11u
#define GD73_NUM_SCAN         16

int gd73_cp_list_channels(const struct gd73_image *img, struct cps_channel *out,
			  size_t cap);
int gd73_cp_get_channel(const struct gd73_image *img, int number,
			struct cps_channel *out);
int gd73_cp_put_channel(struct gd73_image *img, const struct cps_channel *in);

int gd73_cp_list_contacts(const struct gd73_image *img, struct cps_contact *out,
			  size_t cap);
int gd73_cp_put_contact(struct gd73_image *img, const struct cps_contact *in);

int gd73_cp_list_zones(const struct gd73_image *img, struct cps_zone *out,
		       size_t cap);
int gd73_cp_get_zone(const struct gd73_image *img, int number,
		     struct cps_zone *out);
int gd73_cp_put_zone(struct gd73_image *img, const struct cps_zone *in);

int gd73_cp_list_scan_lists(const struct gd73_image *img,
			    struct cps_scan_list *out, size_t cap);
int gd73_cp_put_scan_list(struct gd73_image *img,
			  const struct cps_scan_list *in);

int gd73_cp_list_rx_groups(const struct gd73_image *img,
			   struct cps_rx_group *out, size_t cap);
int gd73_cp_put_rx_group(struct gd73_image *img, const struct cps_rx_group *in);

#endif /* GD73_CODEPLUG_H */
