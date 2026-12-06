CC      ?= gcc
CFLAGS  ?= -O2 -g -Wall -Wextra -Wpedantic -std=c11
CPPFLAGS += -Icommon/include -Ithird_party
LDFLAGS ?=
PREFIX  ?= /usr/local
LIBS    ?= -lm -pthread

BIN = codeplug-studio

COMMON_SRCS = common/src/cps_util.c common/src/cps_serial.c common/src/cps_backends.c \
	common/src/cps_userdb.c common/src/cps_http.c common/src/cps_talkgroups.c \
	common/src/cps_repeaters.c
NICFW_SRCS = backends/nicfw/backend.c \
	backends/nicfw/protocol.c \
	backends/nicfw/eeprom.c \
	backends/nicfw/codeplug.c \
	backends/nicfw/settings.c \
	backends/nicfw/json_io.c
ANYTONE_SRCS = backends/anytone/backend.c \
	backends/anytone/protocol.c \
	backends/anytone/image.c \
	backends/anytone/codeplug.c \
	backends/anytone/util.c \
	backends/anytone/schema.c \
	backends/anytone/schema_catalog.c \
	backends/anytone/callsigndb.c
TYT_SRCS = backends/tyt/backend.c \
	backends/tyt/dfu.c \
	backends/tyt/protocol.c \
	backends/tyt/image.c \
	backends/tyt/codeplug.c \
	backends/tyt/settings.c \
	backends/tyt/util.c \
	backends/tyt/callsigndb.c
RADIODDITY_SRCS = backends/radioddity/backend.c \
	backends/radioddity/hid.c \
	backends/radioddity/protocol.c \
	backends/radioddity/image.c \
	backends/radioddity/codeplug.c \
	backends/radioddity/util.c \
	backends/radioddity/callsigndb.c
OPENGD77_SRCS = backends/opengd77/backend.c \
	backends/opengd77/protocol.c \
	backends/opengd77/image.c \
	backends/opengd77/codeplug.c \
	backends/opengd77/util.c \
	backends/opengd77/callsigndb.c
RADIOFOUNDRY_SRCS = backends/radiofoundry/backend.c \
	backends/radiofoundry/debuglink.c \
	backends/radiofoundry/lz4_block.c \
	backends/radiofoundry/cps_fast.c
DM32UV_SRCS = backends/dm32uv/backend.c \
	backends/dm32uv/protocol.c \
	backends/dm32uv/image.c \
	backends/dm32uv/codeplug.c \
	backends/dm32uv/util.c \
	backends/dm32uv/callsigndb.c
GD73_SRCS = backends/gd73/backend.c \
	backends/gd73/protocol.c \
	backends/gd73/image.c \
	backends/gd73/codeplug.c \
	backends/gd73/util.c
DR1801UV_SRCS = backends/dr1801uv/backend.c \
	backends/dr1801uv/protocol.c \
	backends/dr1801uv/image.c \
	backends/dr1801uv/codeplug.c \
	backends/dr1801uv/util.c
OPENRTX_SRCS = backends/openrtx/backend.c \
	backends/openrtx/protocol.c \
	backends/openrtx/image.c \
	backends/openrtx/codeplug.c \
	backends/openrtx/backup.c \
	backends/openrtx/util.c
BACKEND_SRCS = $(ANYTONE_SRCS) $(NICFW_SRCS) $(TYT_SRCS) $(RADIODDITY_SRCS) \
	$(OPENGD77_SRCS) $(RADIOFOUNDRY_SRCS) $(DM32UV_SRCS) $(GD73_SRCS) \
	$(DR1801UV_SRCS) $(OPENRTX_SRCS)
CLI_SRCS = ui/cli/main.c
GTK_SRCS = ui/gtk/main.c ui/gtk/table.c ui/gtk/channels.c ui/gtk/settings.c \
	ui/gtk/bands.c ui/gtk/contacts.c ui/gtk/zones.c ui/gtk/radio_ids.c \
	ui/gtk/scan_lists.c ui/gtk/rx_groups.c ui/gtk/optional.c

ADW_CFLAGS := $(shell pkg-config --cflags libadwaita-1 2>/dev/null)
ADW_LIBS   := $(shell pkg-config --libs libadwaita-1 2>/dev/null)
USB_CFLAGS := $(shell pkg-config --cflags libusb-1.0 2>/dev/null)
USB_LIBS   := $(shell pkg-config --libs libusb-1.0 2>/dev/null)
CURL_CFLAGS := $(shell pkg-config --cflags libcurl 2>/dev/null)
CURL_LIBS   := $(shell pkg-config --libs libcurl 2>/dev/null)

SRCS = $(COMMON_SRCS) $(BACKEND_SRCS) $(CLI_SRCS) third_party/cJSON.c
ifneq ($(ADW_CFLAGS),)
  CPPFLAGS += -DCPS_HAS_GTK $(ADW_CFLAGS)
  LIBS     += $(ADW_LIBS)
  SRCS     += $(GTK_SRCS)
endif
ifneq ($(USB_CFLAGS),)
  CPPFLAGS += $(USB_CFLAGS)
  LIBS     += $(USB_LIBS)
endif
ifneq ($(CURL_LIBS),)
  CPPFLAGS += -DCPS_HAS_CURL $(CURL_CFLAGS)
  LIBS     += $(CURL_LIBS)
endif

OBJS = $(SRCS:.c=.o)

.PHONY: all clean install uninstall deb lint

all: $(BIN)

$(BIN): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

# Keep backend private headers scoped — both ship a codeplug.h.
backends/nicfw/%.o: CPPFLAGS += -Ibackends/nicfw/include
backends/anytone/%.o: CPPFLAGS += -Ibackends/anytone/include -Ibackends/anytone
backends/tyt/%.o: CPPFLAGS += -Ibackends/tyt/include
backends/radioddity/%.o: CPPFLAGS += -Ibackends/radioddity/include
backends/opengd77/%.o: CPPFLAGS += -Ibackends/opengd77/include
backends/radiofoundry/%.o: CPPFLAGS += -Ibackends/opengd77/include -Ibackends/radiofoundry/include
backends/dm32uv/%.o: CPPFLAGS += -Ibackends/dm32uv/include
backends/gd73/%.o: CPPFLAGS += -Ibackends/gd73/include
backends/dr1801uv/%.o: CPPFLAGS += -Ibackends/dr1801uv/include
backends/openrtx/%.o: CPPFLAGS += -Ibackends/openrtx/include
ui/gtk/%.o: CPPFLAGS += -Iui/gtk

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(BIN)

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)
	install -d $(DESTDIR)$(PREFIX)/share/applications
	install -m 644 packaging/codeplug-studio.desktop \
		$(DESTDIR)$(PREFIX)/share/applications/codeplug-studio.desktop
	install -d $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps
	install -m 644 packaging/icons/hicolor/scalable/apps/codeplug-studio.svg \
		$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/codeplug-studio.svg
	for s in 48 64 128 256 512; do \
		install -d $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps; \
		install -m 644 packaging/icons/hicolor/$${s}x$${s}/apps/codeplug-studio.png \
			$(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/codeplug-studio.png; \
	done
	install -d $(DESTDIR)$(PREFIX)/lib/udev/rules.d
	install -m 644 udev/69-codeplug-studio.rules \
		$(DESTDIR)$(PREFIX)/lib/udev/rules.d/69-codeplug-studio.rules
	install -d $(DESTDIR)$(PREFIX)/share/codeplug-studio/schema/anytone
	install -m 644 backends/anytone/schema/*.json \
		$(DESTDIR)$(PREFIX)/share/codeplug-studio/schema/anytone/

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN)
	rm -f $(DESTDIR)$(PREFIX)/share/applications/codeplug-studio.desktop
	rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/codeplug-studio.svg
	for s in 48 64 128 256 512; do \
		rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/codeplug-studio.png; \
	done
	rm -f $(DESTDIR)$(PREFIX)/lib/udev/rules.d/69-codeplug-studio.rules
	rm -f $(DESTDIR)$(PREFIX)/lib/udev/rules.d/99-codeplug-studio.rules
	rm -rf $(DESTDIR)$(PREFIX)/share/codeplug-studio

deb:
	fakeroot dpkg-buildpackage -b -us -uc

lint: deb
	lintian --fail-on error \
		--suppress-tags bad-distribution-in-changes-file \
		../*.changes ../codeplug-studio_*.deb
