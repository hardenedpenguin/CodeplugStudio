#define _DEFAULT_SOURCE

#include "cps_fast.h"

#include "debuglink.h"
#include "lz4_block.h"
#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RF_BLOCK 4096u
#define RF_CMD RF_DL_CMD_CODEPLUG

enum {
	OP_INFO = 0,
	OP_SUMS = 1,
	OP_READ = 2,
	OP_BEGIN = 3,
	OP_BLOCK = 4,
	OP_DATA = 5,
	OP_END = 6,
	OP_COMMIT = 7,
	OP_STATUS = 8,
	OP_ABORT = 9,
};

enum {
	FMT_LZ4 = 1,
	FMT_BLANK = 2,
};

enum {
	MODE_DIRECT = 0,
	MODE_STAGED = 1,
};

enum {
	ST_IDLE = 0,
	ST_COMMITTING = 3,
	ST_DONE = 4,
	ST_FAILED = 5,
};

/* qdmr UV380 / RadioFoundry openfw image regions (cps_client REGIONS["qdmr"]). */
static const struct {
	uint32_t start;
	uint32_t end;
} rf_regions[] = {
	{ 0x00080u, 0x06060u },
	{ 0x07500u, 0x0b000u },
	{ 0x20000u, 0x211a0u },
	{ 0x9b000u, 0xaee60u },
};

struct rf_fast_info {
	uint8_t version;
	uint8_t flags;
	uint16_t block;
	uint8_t sums_max;
	uint8_t data_max;
	uint16_t read_max;
	uint32_t ee_size;
	uint32_t flash_start;
	uint32_t end;
	uint32_t base;
	uint16_t stage_max;
};

static uint32_t crc32_ieee(const uint8_t *data, size_t n)
{
	uint32_t crc = 0xffffffffu;

	for (size_t i = 0; i < n; i++) {
		crc ^= data[i];
		for (int b = 0; b < 8; b++)
			crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int)(crc & 1u));
	}
	return ~crc;
}

static int is_blank(const uint8_t *p, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		if (p[i] != 0xffu)
			return 0;
	}
	return 1;
}

static void flat_get(const struct ogd_image *img, uint32_t addr, uint8_t *out,
		     uint32_t n)
{
	memset(out, 0xff, n);
	if (!img || !img->have)
		return;
	for (int s = 0; s < 4; s++) {
		uint32_t base = ogd_seg_addr(img->layout, s);
		uint32_t size = ogd_seg_size(s);
		const uint8_t *buf = ogd_seg_buf_c(img, s);
		uint32_t lo = addr > base ? addr : base;
		uint32_t hi = (addr + n < base + size) ? addr + n : base + size;

		if (!buf || lo >= hi)
			continue;
		memcpy(out + (lo - addr), buf + (lo - base), hi - lo);
	}
}

static void flat_put(struct ogd_image *img, uint32_t addr, const uint8_t *in,
		     uint32_t n)
{
	if (!img || !img->have || !in)
		return;
	for (int s = 0; s < 4; s++) {
		uint32_t base = ogd_seg_addr(img->layout, s);
		uint32_t size = ogd_seg_size(s);
		uint8_t *buf = ogd_seg_buf(img, s);
		uint32_t lo = addr > base ? addr : base;
		uint32_t hi = (addr + n < base + size) ? addr + n : base + size;

		if (!buf || lo >= hi)
			continue;
		memcpy(buf + (lo - base), in + (lo - addr), hi - lo);
	}
}

static int collect_addrs(uint32_t *addrs, int cap)
{
	int n = 0;

	for (size_t r = 0; r < sizeof(rf_regions) / sizeof(rf_regions[0]); r++) {
		uint32_t s = rf_regions[r].start - (rf_regions[r].start % RF_BLOCK);
		uint32_t e = rf_regions[r].end;

		for (uint32_t a = s; a < e; a += RF_BLOCK) {
			int dup = 0;
			for (int i = 0; i < n; i++) {
				if (addrs[i] == a) {
					dup = 1;
					break;
				}
			}
			if (dup)
				continue;
			if (n >= cap)
				return -1;
			addrs[n++] = a;
		}
	}
	/* Keep ascending order for SUMS runs. */
	for (int i = 0; i < n; i++) {
		for (int j = i + 1; j < n; j++) {
			if (addrs[j] < addrs[i]) {
				uint32_t t = addrs[i];
				addrs[i] = addrs[j];
				addrs[j] = t;
			}
		}
	}
	return n;
}

static int region_covers_block(uint32_t addr)
{
	for (size_t r = 0; r < sizeof(rf_regions) / sizeof(rf_regions[0]); r++) {
		if (rf_regions[r].start <= addr &&
		    addr + RF_BLOCK <= rf_regions[r].end)
			return 1;
	}
	return 0;
}

static long elapsed_ms(const struct timespec *t0)
{
	struct timespec t1;

	clock_gettime(CLOCK_MONOTONIC, &t1);
	return (t1.tv_sec - t0->tv_sec) * 1000L +
	       (t1.tv_nsec - t0->tv_nsec) / 1000000L;
}

static int cp_ok(struct rf_debuglink *dl, uint8_t op, const uint8_t *req,
		 size_t req_len, uint8_t *out, size_t out_cap, size_t *out_len,
		 int timeout_ms)
{
	uint8_t payload[65];
	uint8_t st;
	long end_ms = timeout_ms > 0 ? timeout_ms : 2000;
	struct timespec ts0;

	if (req_len > 64)
		return -1;
	payload[0] = op;
	if (req_len && req)
		memcpy(payload + 1, req, req_len);

	clock_gettime(CLOCK_MONOTONIC, &ts0);
	for (;;) {
		long left = end_ms - elapsed_ms(&ts0);
		int wait;

		if (left <= 0)
			return -1;
		/* Cap each request wait; remaining budget covers BUSY retries. */
		wait = left > 2000 ? 2000 : (int)left;
		if (rf_dl_request(dl, RF_CMD, payload, 1 + req_len, &st, out,
				  out_cap, out_len, wait) != 0)
			return -1;
		if (st == RF_DL_ST_OK)
			return 0;
		if (st == RF_DL_ST_BUSY) {
			left = end_ms - elapsed_ms(&ts0);
			if (left <= 0)
				return -1;
			usleep(20000);
			continue;
		}
		/* unknown / unavailable → probe miss */
		if (st == RF_DL_ST_UNKNOWN || st == RF_DL_ST_UNAVAIL)
			return 1;
		return -1;
	}
}

static int parse_info(const uint8_t *d, size_t n, struct rf_fast_info *info)
{
	if (!d || !info || n < 26)
		return -1;
	info->version = d[0];
	info->flags = d[1];
	info->block = (uint16_t)d[2] | ((uint16_t)d[3] << 8);
	info->sums_max = d[4];
	info->data_max = d[5];
	info->read_max = (uint16_t)d[6] | ((uint16_t)d[7] << 8);
	memcpy(&info->ee_size, d + 8, 4);
	memcpy(&info->flash_start, d + 12, 4);
	memcpy(&info->end, d + 16, 4);
	memcpy(&info->base, d + 20, 4);
	info->stage_max = (uint16_t)d[24] | ((uint16_t)d[25] << 8);
	if (info->block != RF_BLOCK || info->version < 1)
		return -1;
	if (info->sums_max < 1)
		info->sums_max = 1;
	if (info->data_max < 1 || info->data_max > 61)
		info->data_max = 61;
	return 0;
}

int rf_cps_fast_probe(int fd, enum ogd_layout layout)
{
	struct rf_debuglink dl;
	uint8_t out[64];
	size_t out_len = 0;
	struct rf_fast_info info;
	int rc;

	/* Host regions are the UV380 openfw map only. */
	if (fd < 0 || layout != OGD_LAYOUT_UV380)
		return 1;
	rf_dl_init(&dl, fd);
	rf_dl_flush(&dl);
	/* Short timeout: radios without CONFIG_CPS_FAST must fall back quickly. */
	rc = cp_ok(&dl, OP_INFO, NULL, 0, out, sizeof(out), &out_len, 400);
	if (rc != 0)
		return 1;
	return parse_info(out, out_len, &info) == 0 ? 0 : 1;
}

int rf_cps_fast_quiesce(int fd)
{
	struct rf_debuglink dl;
	size_t out_len = 0;
	int rc;
	int saw_commit = 0;

	if (fd < 0)
		return -1;
	rf_dl_init(&dl, fd);
	rf_dl_flush(&dl);

	/* ABORT is ignored/busy while a commit runs; safe either way. */
	(void)cp_ok(&dl, OP_ABORT, NULL, 0, NULL, 0, &out_len, 1000);

	for (int i = 0; i < 600; i++) {
		uint8_t stbuf[8];
		size_t stlen = 0;
		uint8_t state;

		rc = cp_ok(&dl, OP_STATUS, NULL, 0, stbuf, sizeof(stbuf), &stlen,
			   2000);
		if (rc != 0)
			return rc > 0 ? 0 : -1; /* unavailable: nothing to wait on */
		if (stlen < 1)
			return -1;
		state = stbuf[0];
		if (state == ST_COMMITTING) {
			saw_commit = 1;
			usleep(20000);
			continue;
		}
		/* idle / done / failed — safe for openfw. Also accept a quiet
		 * non-commit state after ABORT when we never saw committing. */
		if (state == ST_IDLE || state == ST_DONE || state == ST_FAILED ||
		    !saw_commit)
			return 0;
		usleep(20000);
	}
	return -1;
}

static int read_sums(struct rf_debuglink *dl, const struct rf_fast_info *info,
		     const uint32_t *addrs, int naddrs, uint32_t *crcs,
		     uint8_t *blank)
{
	int i = 0;

	while (i < naddrs) {
		uint8_t req[5];
		uint8_t out[8 + 16 * 4];
		size_t out_len = 0;
		uint8_t k = 1;
		uint16_t mask;
		int rc;

		while (k < info->sums_max && i + k < naddrs &&
		       addrs[i + k] == addrs[i] + k * RF_BLOCK)
			k++;
		req[0] = (uint8_t)(addrs[i] & 0xff);
		req[1] = (uint8_t)((addrs[i] >> 8) & 0xff);
		req[2] = (uint8_t)((addrs[i] >> 16) & 0xff);
		req[3] = (uint8_t)((addrs[i] >> 24) & 0xff);
		req[4] = k;
		rc = cp_ok(dl, OP_SUMS, req, 5, out, sizeof(out), &out_len, 5000);
		if (rc != 0)
			return -1;
		if (out_len < 7u + 4u * k)
			return -1;
		mask = (uint16_t)out[5] | ((uint16_t)out[6] << 8);
		for (uint8_t j = 0; j < k; j++) {
			memcpy(&crcs[i + j], out + 7 + 4 * j, 4);
			blank[i + j] = (uint8_t)((mask >> j) & 1u);
		}
		i += k;
	}
	return 0;
}

static int read_one_block(struct rf_debuglink *dl, const struct rf_fast_info *info,
			  uint32_t addr, uint8_t *block)
{
	uint8_t stream[4128];
	size_t stream_len = 0;
	uint32_t total = 0;
	uint8_t fmt = 0;
	uint32_t crc = 0;
	int have_hdr = 0;

	memset(block, 0xff, RF_BLOCK);
	while (!have_hdr || stream_len < total) {
		uint8_t req[6];
		uint8_t out[1024];
		size_t out_len = 0;
		uint32_t a, crc_;
		uint16_t total_, off;
		uint8_t fmt_;
		int rc;

		req[0] = (uint8_t)(addr & 0xff);
		req[1] = (uint8_t)((addr >> 8) & 0xff);
		req[2] = (uint8_t)((addr >> 16) & 0xff);
		req[3] = (uint8_t)((addr >> 24) & 0xff);
		req[4] = (uint8_t)(stream_len & 0xff);
		req[5] = (uint8_t)((stream_len >> 8) & 0xff);
		rc = cp_ok(dl, OP_READ, req, 6, out, sizeof(out), &out_len, 5000);
		if (rc != 0)
			return -1;
		if (out_len < 14)
			return -1;
		memcpy(&a, out, 4);
		fmt_ = out[4];
		memcpy(&total_, out + 5, 2);
		memcpy(&crc_, out + 7, 4);
		memcpy(&off, out + 11, 2);
		if (a != addr || off != stream_len)
			return -1;
		if (have_hdr && (fmt_ != fmt || total_ != total || crc_ != crc))
			return -1;
		fmt = fmt_;
		total = total_;
		crc = crc_;
		have_hdr = 1;
		if (fmt == FMT_BLANK)
			break;
		if (out_len > 14) {
			size_t chunk = out_len - 14;
			if (stream_len + chunk > sizeof(stream))
				return -1;
			memcpy(stream + stream_len, out + 14, chunk);
			stream_len += chunk;
		} else if (stream_len < total) {
			return -1;
		}
		(void)info;
	}

	if (fmt == FMT_BLANK) {
		memset(block, 0xff, RF_BLOCK);
	} else if (rf_lz4_decode(stream, stream_len, block, RF_BLOCK) != 0) {
		return -1;
	}
	if (crc32_ieee(block, RF_BLOCK) != crc)
		return -1;
	return 0;
}

static int write_one_block(struct rf_debuglink *dl, const struct rf_fast_info *info,
			   uint32_t addr, const uint8_t *data)
{
	uint8_t stream[4128];
	int stream_len;
	uint8_t req[11];
	uint32_t crc = crc32_ieee(data, RF_BLOCK);
	int blank = is_blank(data, RF_BLOCK);
	size_t out_len = 0;
	int rc;

	if (blank) {
		stream_len = 0;
	} else {
		stream_len = rf_lz4_encode(data, RF_BLOCK, stream, sizeof(stream));
		if (stream_len < 0)
			return -1;
	}

	req[0] = (uint8_t)(addr & 0xff);
	req[1] = (uint8_t)((addr >> 8) & 0xff);
	req[2] = (uint8_t)((addr >> 16) & 0xff);
	req[3] = (uint8_t)((addr >> 24) & 0xff);
	req[4] = blank ? FMT_BLANK : FMT_LZ4;
	req[5] = (uint8_t)(stream_len & 0xff);
	req[6] = (uint8_t)((stream_len >> 8) & 0xff);
	memcpy(req + 7, &crc, 4);
	rc = cp_ok(dl, OP_BLOCK, req, 11, NULL, 0, &out_len, 5000);
	if (rc != 0)
		return -1;

	for (int off = 0; off < stream_len; off += info->data_max) {
		uint8_t dreq[2 + 61];
		int n = stream_len - off;

		if (n > info->data_max)
			n = info->data_max;
		dreq[0] = (uint8_t)(off & 0xff);
		dreq[1] = (uint8_t)((off >> 8) & 0xff);
		memcpy(dreq + 2, stream + off, (size_t)n);
		rc = cp_ok(dl, OP_DATA, dreq, (size_t)(2 + n), NULL, 0, &out_len,
			   5000);
		if (rc != 0)
			return -1;
	}

	rc = cp_ok(dl, OP_END, NULL, 0, NULL, 0, &out_len, 8000);
	return rc == 0 ? 0 : -1;
}

int rf_cps_fast_read(int fd, struct ogd_image *img, uint32_t radio_type,
		     cps_progress_fn cb, void *ud)
{
	struct rf_debuglink dl;
	struct rf_fast_info info;
	uint32_t addrs[256];
	uint32_t crcs[256];
	uint8_t blank[256];
	uint8_t out[64];
	size_t out_len = 0;
	int naddrs;
	int rc;
	struct ogd_image tmp;

	if (fd < 0 || !img)
		return -1;
	if (ogd_layout_from_type(radio_type) != OGD_LAYOUT_UV380)
		return 1;

	rf_dl_init(&dl, fd);
	rf_dl_flush(&dl);
	rc = cp_ok(&dl, OP_INFO, NULL, 0, out, sizeof(out), &out_len, 2000);
	if (rc != 0)
		return rc > 0 ? 1 : -1;
	if (parse_info(out, out_len, &info) != 0)
		return 1;

	naddrs = collect_addrs(addrs, 256);
	if (naddrs < 1)
		return -1;
	if (read_sums(&dl, &info, addrs, naddrs, crcs, blank) != 0)
		return -1;

	ogd_image_init(&tmp);
	ogd_model_set_from_type(&tmp, radio_type);
	snprintf(tmp.model_name, sizeof(tmp.model_name), "RadioFoundry %s",
		 ogd_radio_type_name(radio_type));
	if (ogd_image_alloc(&tmp) != 0)
		return -1;

	for (int i = 0; i < naddrs; i++) {
		uint8_t block[RF_BLOCK];

		if (blank[i]) {
			memset(block, 0xff, RF_BLOCK);
		} else if (read_one_block(&dl, &info, addrs[i], block) != 0) {
			ogd_image_free(&tmp);
			return -1;
		}
		flat_put(&tmp, addrs[i], block, RF_BLOCK);
		if (cb)
			cb((unsigned long)(i + 1), (unsigned long)naddrs, "read",
			   ud);
	}

	ogd_image_steal(img, &tmp);
	return 0;
}

int rf_cps_fast_write(int fd, const struct ogd_image *img, cps_progress_fn cb,
		      void *ud)
{
	struct rf_debuglink dl;
	struct rf_fast_info info;
	uint32_t addrs[256];
	uint32_t crcs[256];
	uint8_t blank[256];
	uint8_t out[64];
	size_t out_len = 0;
	int naddrs;
	int rc;
	int mode;
	uint32_t jobs[256];
	uint8_t job_data[256][RF_BLOCK];
	int njobs = 0;

	if (fd < 0 || !img || !img->have)
		return -1;
	if (img->layout != OGD_LAYOUT_UV380)
		return 1;

	rf_dl_init(&dl, fd);
	rf_dl_flush(&dl);
	rc = cp_ok(&dl, OP_INFO, NULL, 0, out, sizeof(out), &out_len, 2000);
	if (rc != 0)
		return rc > 0 ? 1 : -1;
	if (parse_info(out, out_len, &info) != 0)
		return 1;

	naddrs = collect_addrs(addrs, 256);
	if (naddrs < 1)
		return -1;
	if (read_sums(&dl, &info, addrs, naddrs, crcs, blank) != 0)
		return -1;

	for (int i = 0; i < naddrs; i++) {
		uint32_t a = addrs[i];
		uint8_t want[RF_BLOCK];
		uint8_t have[RF_BLOCK];

		flat_get(img, a, want, RF_BLOCK);
		if (!region_covers_block(a)) {
			if (blank[i])
				memset(have, 0xff, RF_BLOCK);
			else if (read_one_block(&dl, &info, a, have) != 0)
				return -1;
			for (size_t r = 0; r < sizeof(rf_regions) / sizeof(rf_regions[0]);
			     r++) {
				uint32_t lo = rf_regions[r].start > a
						      ? rf_regions[r].start
						      : a;
				uint32_t hi = rf_regions[r].end < a + RF_BLOCK
						      ? rf_regions[r].end
						      : a + RF_BLOCK;
				if (lo < hi)
					memcpy(have + (lo - a), want + (lo - a),
					       hi - lo);
			}
			memcpy(want, have, RF_BLOCK);
		}
		if (crc32_ieee(want, RF_BLOCK) == crcs[i])
			continue;
		if (njobs >= 256)
			return -1;
		jobs[njobs] = a;
		memcpy(job_data[njobs], want, RF_BLOCK);
		njobs++;
	}

	if (njobs == 0) {
		if (cb)
			cb(1, 1, "write", ud);
		return 0;
	}

	mode = (info.flags & 1) && njobs <= info.stage_max ? MODE_STAGED
							   : MODE_DIRECT;
	{
		uint8_t m = (uint8_t)mode;
		rc = cp_ok(&dl, OP_BEGIN, &m, 1, out, sizeof(out), &out_len, 5000);
		if (rc != 0)
			return -1;
	}

	for (int i = 0; i < njobs; i++) {
		if (write_one_block(&dl, &info, jobs[i], job_data[i]) != 0) {
			(void)cp_ok(&dl, OP_ABORT, NULL, 0, NULL, 0, &out_len, 2000);
			return -1;
		}
		if (cb)
			cb((unsigned long)(i + 1), (unsigned long)njobs, "write",
			   ud);
	}

	rc = cp_ok(&dl, OP_COMMIT, NULL, 0, NULL, 0, &out_len, 5000);
	if (rc != 0)
		return -1;

	if (mode == MODE_STAGED) {
		for (int poll = 0; poll < 600; poll++) {
			uint8_t stbuf[8];
			size_t stlen = 0;

			rc = cp_ok(&dl, OP_STATUS, NULL, 0, stbuf, sizeof(stbuf),
				   &stlen, 2000);
			if (rc != 0)
				return -1;
			if (stlen >= 1 && stbuf[0] == ST_DONE)
				return 0;
			if (stlen >= 1 && stbuf[0] != ST_COMMITTING)
				return -1;
			usleep(20000);
		}
		return -1;
	}
	return 0;
}
