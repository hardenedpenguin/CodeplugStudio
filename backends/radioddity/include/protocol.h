#ifndef RADIODDITY_PROTOCOL_H
#define RADIODDITY_PROTOCOL_H

#include "hid.h"

#include <stddef.h>
#include <stdint.h>

enum rd_bank {
	RD_BANK_NONE = -1,
	RD_BANK_LOWER = 0, /* EEPROM / codeplug lower */
	RD_BANK_UPPER = 1, /* FLASH / codeplug upper */
};

struct rd_dev {
	struct rd_hid *hid;
	enum rd_bank current_bank;
	int in_program;
	char model_id[32]; /* raw ID: "MD-760P" or "BF-5R" */
};

int rd_enter_program(struct rd_dev *dev);
int rd_leave_program(struct rd_dev *dev, int writing);
int rd_select_bank(struct rd_dev *dev, enum rd_bank bank);

/* Read/write nbytes (multiple of 32) at absolute radio address. */
int rd_read_blocks(struct rd_dev *dev, uint32_t addr, uint8_t *data, int nbytes);
int rd_write_blocks(struct rd_dev *dev, uint32_t addr, const uint8_t *data,
		    int nbytes);

#endif /* RADIODDITY_PROTOCOL_H */
