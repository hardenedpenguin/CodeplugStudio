#ifndef DR1801UV_PROTOCOL_H
#define DR1801UV_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

/* Same Prolific cable ID as DM-32UV — distinguish via identify. */
#define DR_VID 0x067bu
#define DR_PID 0x23a3u

#define DR_BAUD_CMD  9600
#define DR_BAUD_READ 115200
#define DR_BAUD_WRITE 9600

#define DR_IMAGE_SIZE   0x1dd90u
#define DR_WRITE_OFFSET 0x00000304u
#define DR_WRITE_SIZE   0x0001da8cu

struct dr_dev {
	int fd;
	char path[256];
	char model_id[32];
	char info[128];
	int in_prog;
};

int dr_probe(char *dev_out, size_t dev_out_sz);
int dr_open(struct dr_dev *dev, const char *path);
void dr_close(struct dr_dev *dev);

int dr_enter_program(struct dr_dev *dev);
int dr_identify(struct dr_dev *dev);

int dr_read_codeplug(struct dr_dev *dev, uint8_t *data, size_t size,
		     void (*progress)(unsigned long done, unsigned long total,
				      void *ud),
		     void *ud);
int dr_write_codeplug(struct dr_dev *dev, const uint8_t *data, size_t size,
		      void (*progress)(unsigned long done, unsigned long total,
				       void *ud),
		      void *ud);

#endif /* DR1801UV_PROTOCOL_H */
