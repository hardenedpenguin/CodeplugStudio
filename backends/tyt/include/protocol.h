#ifndef TYT_PROTOCOL_H
#define TYT_PROTOCOL_H

#include "dfu.h"

#include <stddef.h>
#include <stdint.h>

#define TYT_BLOCK 1024u

/* Enter programming mode and read radio id string (e.g. "MD-UV380"). */
int tyt_enter_program(struct tyt_dfu *d);
int tyt_identify(struct tyt_dfu *d, char *id_out, size_t id_out_sz);
int tyt_reboot(struct tyt_dfu *d);

/* Read/write radio memory in TYT_BLOCK chunks. addr must be TYT_BLOCK-aligned. */
int tyt_mem_read(struct tyt_dfu *d, uint32_t addr, uint8_t *buf, size_t len);
int tyt_mem_write(struct tyt_dfu *d, uint32_t addr, const uint8_t *buf, size_t len);
int tyt_mem_erase(struct tyt_dfu *d, uint32_t addr, size_t len);

#endif /* TYT_PROTOCOL_H */
