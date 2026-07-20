CC      ?= gcc
CFLAGS  ?= -O2 -g -Wall -Wextra -Wpedantic -std=c11
CPPFLAGS += -Icommon/include -Ithird_party
LDFLAGS ?=
PREFIX  ?= /usr/local
LIBS    ?= -lm -pthread

BIN = codeplug-studio

COMMON_SRCS = common/src/cps_util.c common/src/cps_serial.c common/src/cps_backends.c
BACKEND_SRCS = backends/anytone/backend.c backends/nicfw/backend.c
CLI_SRCS = ui/cli/main.c
GTK_SRCS = ui/gtk/main.c

ADW_CFLAGS := $(shell pkg-config --cflags libadwaita-1 2>/dev/null)
ADW_LIBS   := $(shell pkg-config --libs libadwaita-1 2>/dev/null)

SRCS = $(COMMON_SRCS) $(BACKEND_SRCS) $(CLI_SRCS) third_party/cJSON.c
ifneq ($(ADW_CFLAGS),)
  CPPFLAGS += -DCPS_HAS_GTK $(ADW_CFLAGS)
  LIBS     += $(ADW_LIBS)
  SRCS     += $(GTK_SRCS)
endif

OBJS = $(SRCS:.c=.o)

.PHONY: all clean install uninstall

all: $(BIN)

$(BIN): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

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
	install -d $(DESTDIR)$(PREFIX)/lib/udev/rules.d
	install -m 644 udev/99-codeplug-studio.rules \
		$(DESTDIR)$(PREFIX)/lib/udev/rules.d/99-codeplug-studio.rules

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN)
	rm -f $(DESTDIR)$(PREFIX)/share/applications/codeplug-studio.desktop
	rm -f $(DESTDIR)$(PREFIX)/lib/udev/rules.d/99-codeplug-studio.rules
