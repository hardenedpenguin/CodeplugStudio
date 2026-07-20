/* Shared Codeplug Studio types — backend plugin interface. */
#ifndef CPS_BACKEND_H
#define CPS_BACKEND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum cps_capability {
	CPS_CAP_CHANNELS_ANALOG = 1u << 0,
	CPS_CAP_CHANNELS_DMR = 1u << 1,
	CPS_CAP_CONTACTS = 1u << 2,
	CPS_CAP_ZONES = 1u << 3,
	CPS_CAP_SCAN_LISTS = 1u << 4,
	CPS_CAP_RADIO_IDS = 1u << 5,
	CPS_CAP_APRS = 1u << 6,
	CPS_CAP_BAND_PLANS = 1u << 7,
	CPS_CAP_POWER_TABLES = 1u << 8,
	CPS_CAP_SETTINGS = 1u << 9,
};

struct cps_identity {
	char vendor[32];
	char model[32];
	char firmware[32];
	char backend_id[32];
};

struct cps_session {
	const struct cps_backend *backend;
	int fd;
	void *priv;
};

typedef void (*cps_progress_fn)(unsigned long done, unsigned long total,
				const char *msg, void *ud);

struct cps_backend {
	const char *id;
	const char *display_name;
	uint32_t capabilities;

	int (*probe)(char *dev_out, size_t dev_out_sz);
	int (*open)(struct cps_session **out, const char *device);
	void (*close)(struct cps_session *s);
	int (*identify)(struct cps_session *s, struct cps_identity *id);
	int (*read_all)(struct cps_session *s, cps_progress_fn cb, void *ud);
	int (*write_all)(struct cps_session *s, cps_progress_fn cb, void *ud);
	int (*import_file)(struct cps_session *s, const char *path);
	int (*export_file)(struct cps_session *s, const char *path);
	int (*write_allowed)(struct cps_session *s, char *err, size_t err_sz);
};

/* NULL-terminated list of registered backends. */
const struct cps_backend *const *cps_backends(void);
const struct cps_backend *cps_backend_find(const char *id);

/* Auto-pick first backend whose probe succeeds. */
const struct cps_backend *cps_backend_autodetect(char *dev_out, size_t dev_out_sz);

#ifdef __cplusplus
}
#endif

#endif /* CPS_BACKEND_H */
