#ifndef GD73_PROTOCOL_H
#define GD73_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define GD73_VID   0x1206u
#define GD73_PID   0x0227u
#define GD73_BLOCK 0x35u

struct gd73_dev;

int gd73_probe(void);
struct gd73_dev *gd73_open(void);
void gd73_close(struct gd73_dev *dev);

int gd73_enter_program(struct gd73_dev *dev);
int gd73_read_start(struct gd73_dev *dev);
int gd73_read_block(struct gd73_dev *dev, uint32_t addr, uint8_t *data);
int gd73_read_finish(struct gd73_dev *dev);
int gd73_write_block(struct gd73_dev *dev, uint32_t addr, const uint8_t *data);

#endif /* GD73_PROTOCOL_H */
