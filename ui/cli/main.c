#include "cps_backend.h"
#include "cps_serial.h"
#include "cps_version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *argv0)
{
	fprintf(stderr,
		"%s %s — multi-radio Linux CPS\n\n"
		"Usage:\n"
		"  %s backends              List radio backends\n"
		"  %s detect                Probe USB ports per backend\n"
		"  %s ui                    Launch GTK frontend\n"
		"  %s version               Print version\n"
		"  %s help                  This help\n",
		CPS_APP_NAME, CPS_VERSION, argv0, argv0, argv0, argv0, argv0);
}

static int cmd_backends(void)
{
	printf("Registered backends:\n");
	for (const struct cps_backend *const *p = cps_backends(); *p; p++) {
		printf("  %-10s  %s  (caps=0x%x)\n", (*p)->id, (*p)->display_name,
		       (*p)->capabilities);
	}
	return 0;
}

static int cmd_detect(void)
{
	int any = 0;
	for (const struct cps_backend *const *p = cps_backends(); *p; p++) {
		char dev[128];
		if ((*p)->probe && (*p)->probe(dev, sizeof(dev)) == 0) {
			printf("%-10s  %s\n", (*p)->id, dev);
			any = 1;
		} else {
			printf("%-10s  (not found)\n", (*p)->id);
		}
	}
	if (!any) {
		fprintf(stderr, "No supported radios detected.\n");
		return 1;
	}
	return 0;
}

/* Declared in ui/gtk when CPS_HAS_GTK is set; weak stub otherwise. */
int cps_gtk_run(int argc, char **argv) __attribute__((weak));

int cps_gtk_run(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	fprintf(stderr,
		"GTK UI was not linked into this build.\n"
		"Install libgtk-4-dev libadwaita-1-dev and rebuild.\n");
	return 1;
}

int main(int argc, char **argv)
{
	const char *cmd = argc > 1 ? argv[1] : "help";

	if (strcmp(cmd, "help") == 0 || strcmp(cmd, "-h") == 0 ||
	    strcmp(cmd, "--help") == 0) {
		usage(argv[0]);
		return 0;
	}
	if (strcmp(cmd, "version") == 0 || strcmp(cmd, "--version") == 0) {
		printf("%s %s\n", CPS_BIN_NAME, CPS_VERSION);
		return 0;
	}
	if (strcmp(cmd, "backends") == 0)
		return cmd_backends();
	if (strcmp(cmd, "detect") == 0)
		return cmd_detect();
	if (strcmp(cmd, "ui") == 0)
		return cps_gtk_run(argc, argv);

	fprintf(stderr, "Unknown command: %s\n", cmd);
	usage(argv[0]);
	return 1;
}
