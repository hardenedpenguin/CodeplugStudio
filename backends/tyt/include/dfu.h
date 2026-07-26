#ifndef TYT_DFU_H
#define TYT_DFU_H

#include <stddef.h>
#include <stdint.h>

#define TYT_DFU_VID 0x0483
#define TYT_DFU_PID 0xdf11

struct tyt_dfu;

/* Open first matching STM32 DFU device (TYT/Retevis in program mode). */
struct tyt_dfu *tyt_dfu_open(void);
void tyt_dfu_close(struct tyt_dfu *d);
int tyt_dfu_is_open(const struct tyt_dfu *d);

/* Probe: 0 if a matching DFU device is present. */
int tyt_dfu_probe(void);

int tyt_dfu_download(struct tyt_dfu *d, unsigned block, uint8_t *data, unsigned len);
int tyt_dfu_upload(struct tyt_dfu *d, unsigned block, uint8_t *data, unsigned len);
int tyt_dfu_wait_idle(struct tyt_dfu *d);

#endif /* TYT_DFU_H */
