#ifndef ORX_PROTOCOL_H
#define ORX_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define ORX_PROTO_STDIO 0x00
#define ORX_PROTO_CAT 0x01
#define ORX_PROTO_FMP 0x02
#define ORX_PROTO_DAT 0x03

#define ORX_BAUD 115200

/* Send a framed rtxlink packet (SLIP + ProtoID + payload + CRC16). */
int orx_frame_send(int fd, uint8_t proto, const uint8_t *payload, size_t len);

/*
 * Receive one framed packet. proto_out/payload written on success.
 * payload_cap is max payload bytes (excluding proto/crc).
 * Returns payload length, or -1 on error/timeout.
 */
int orx_frame_recv(int fd, uint8_t *proto_out, uint8_t *payload,
		   size_t payload_cap, int timeout_ms);

/* CAT: get radio identifier string (resource 'IN'). */
int orx_cat_info(int fd, char *out, size_t out_sz);

/* CAT: enter file-transfer mode (resource 'FT'). */
int orx_cat_ftm(int fd);

struct orx_meminfo {
	uint32_t size;
	uint8_t flags;
	char name[28];
};

int orx_fmp_meminfo(int fd, struct orx_meminfo *out, size_t cap, size_t *n_out);
/* expected_size comes from meminfo; DUMP reply is only status. */
int orx_fmp_dump(int fd, unsigned mem_index, size_t expected_size, uint8_t **data_out,
		 size_t *size_out,
		 void (*progress)(unsigned long done, unsigned long total,
				  const char *msg, void *ud),
		 void *ud);
int orx_fmp_flash(int fd, unsigned mem_index, const uint8_t *data, size_t size,
		  void (*progress)(unsigned long done, unsigned long total,
				   const char *msg, void *ud),
		  void *ud);

/* Filesystem FMP (when the radio exposes a FS). Paths max 128 chars. */
int orx_fmp_list(int fd, const char *path, char *names_out, size_t names_cap,
		 size_t *n_out);
int orx_fmp_read_file(int fd, const char *path, uint8_t **data_out, size_t *size_out,
		      void (*progress)(unsigned long done, unsigned long total,
				       const char *msg, void *ud),
		      void *ud);
int orx_fmp_write_file(int fd, const char *path, const uint8_t *data, size_t size,
		       void (*progress)(unsigned long done, unsigned long total,
					const char *msg, void *ud),
		       void *ud);

#endif
