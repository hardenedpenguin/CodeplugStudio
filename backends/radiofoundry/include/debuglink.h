#ifndef RADIOFOUNDRY_DEBUGLINK_H
#define RADIOFOUNDRY_DEBUGLINK_H

#include <stddef.h>
#include <stdint.h>

#define RF_DL_SOF1 0xa5u
#define RF_DL_SOF2 0x5au
#define RF_DL_CMD_CODEPLUG 0x1cu
#define RF_DL_CMD_ERROR 0xffu

#define RF_DL_ST_OK 0
#define RF_DL_ST_UNKNOWN 1
#define RF_DL_ST_BADARG 2
#define RF_DL_ST_BUSY 3
#define RF_DL_ST_UNAVAIL 4

struct rf_debuglink {
	int fd;
	uint8_t seq;
	uint8_t rx[2048];
	size_t rx_len;
};

void rf_dl_init(struct rf_debuglink *dl, int fd);
void rf_dl_flush(struct rf_debuglink *dl);

/*
 * Send command+payload, wait for matching reply.
 * On success: *status = first payload byte, data after status copied to out
 * (cap bytes), *out_len set. Returns 0 on a framed reply, -1 on I/O/timeout.
 */
int rf_dl_request(struct rf_debuglink *dl, uint8_t cmd, const uint8_t *payload,
		  size_t payload_len, uint8_t *status, uint8_t *out,
		  size_t out_cap, size_t *out_len, int timeout_ms);

#endif /* RADIOFOUNDRY_DEBUGLINK_H */
