#ifndef NICFW_PROTOCOL_H
#define NICFW_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

enum nf_cmd {
    NF_CMD_NOP            = 0x00,
    NF_CMD_PING           = 0x01,
    NF_CMD_READ_EEPROM    = 0x30,
    NF_CMD_WRITE_EEPROM   = 0x31,
    NF_CMD_DISABLE_RADIO  = 0x45,
    NF_CMD_ENABLE_RADIO   = 0x46,
    NF_CMD_REBOOT         = 0x49,
};

#define NF_EEPROM_BLOCK_SIZE  32
#define NF_EEPROM_NUM_BLOCKS  256

uint8_t nf_checksum(const uint8_t *data, size_t len);

int nf_ping(int fd);
int nf_radio_disable(int fd);
int nf_radio_enable(int fd);
int nf_radio_reboot(int fd);

int nf_eeprom_read_block(int fd, uint8_t block, uint8_t out[NF_EEPROM_BLOCK_SIZE]);
int nf_eeprom_write_block(int fd, uint8_t block, const uint8_t data[NF_EEPROM_BLOCK_SIZE]);

typedef void (*nf_progress_fn)(unsigned block, unsigned total, void *ctx);

int nf_eeprom_read_all(int fd, uint8_t *eeprom, size_t size, nf_progress_fn cb, void *ctx);
int nf_eeprom_write_all(int fd, const uint8_t *eeprom, size_t size, nf_progress_fn cb, void *ctx);

#endif /* NICFW_PROTOCOL_H */
