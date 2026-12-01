CC = gcc
PKG_CONFIG ?= pkg-config
WAYLAND_SCANNER ?= wayland-scanner
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTUNDRA_ICEGATE_VERSION=\"$(VERSION)\" \
              -DICEGATE_SHARE=\"$(PREFIX)/share/tundra/icegate\"
TUNDRA_INC  = -Isrc -I$(PROTO)
TUNDRA_WL_PKGS = wayland-client xkbcommon
TUNDRA_WL_CFLAGS = $(shell $(PKG_CONFIG) --cflags $(TUNDRA_WL_PKGS))
TUNDRA_SCREEN_LIBS = -ltundra-draw -ltundra-conf $(shell $(PKG_CONFIG) --libs $(TUNDRA_WL_PKGS))

CONF_DEV ?= $(wildcard ../tundra-libconf)
DRAW_DEV ?= $(wildcard ../tundra-libdraw)
TOA_DEV ?= $(wildcard ../tundra-libtoa)
DEV_BUILDS   = $(foreach d,$(CONF_DEV) $(DRAW_DEV) $(TOA_DEV),$(abspath $(d))/build)
TUNDRA_INC  += $(foreach d,$(CONF_DEV) $(DRAW_DEV),-I$(d)/include)
TUNDRA_SCREEN_LIBS := $(DEV_BUILDS:%=-L%) $(DEV_BUILDS:%=-Wl,-rpath-link,%) \
                      $(TUNDRA_SCREEN_LIBS)
TEST_RPATH   = $(DEV_BUILDS:%=-Wl,-rpath,%)
empty :=
TEST_ENV = $(if $(DEV_BUILDS),LD_LIBRARY_PATH=$(subst $(empty) ,:,$(strip $(DEV_BUILDS))))

CFLAGS ?= -Wall -Wextra -O2

DAEMON = tundra-icegate
SCREEN = icegate-screen

TOA ?= toa
ifneq ($(TOA_DEV),)
TOA = $(TEST_ENV) $(abspath $(TOA_DEV))/build/toa
endif
ART = $(patsubst data/art/%.toas,$(BUILD)/art/%.toa,$(wildcard data/art/*.toas))

BUILD = build
SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)
COMMON = cli proto users
DAEMON_OBJS = $(patsubst %,$(BUILD)/%.o,daemon auth session sock serve delay console $(COMMON))
SCREEN_OBJS = $(patsubst %,$(BUILD)/%.o,screen field paint scene stage power $(COMMON))

PROTO = $(BUILD)/protocols
WL_PROTOCOLS = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
LOCK_XML = $(WL_PROTOCOLS)/staging/ext-session-lock/ext-session-lock-v1.xml
PROTO_NAMES = ext-session-lock-v1
PROTO_HDRS = $(PROTO_NAMES:%=$(PROTO)/%-client-protocol.h)
PROTO_SRCS = $(PROTO_NAMES:%=$(PROTO)/%-protocol.c)
PROTO_OBJS = $(PROTO_SRCS:.c=.o)

all: $(DAEMON) $(SCREEN) $(ART)

$(BUILD)/art/%.toa: data/art/%.toas $(wildcard data/art/*.png)
	@mkdir -p $(dir $@)
	$(TOA) build $< -o $@

$(DAEMON): $(DAEMON_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ -lpam

$(SCREEN): $(SCREEN_OBJS) $(PROTO_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(TUNDRA_SCREEN_LIBS)

$(PROTO)/ext-session-lock-v1-client-protocol.h: $(LOCK_XML)
	@mkdir -p $(PROTO)
	$(WAYLAND_SCANNER) client-header $< $@

$(PROTO)/ext-session-lock-v1-protocol.c: $(LOCK_XML)
	@mkdir -p $(PROTO)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO)/%.o: $(PROTO)/%.c
	$(CC) $(CFLAGS) $(TUNDRA_WL_CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.c | $(PROTO_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		$(TUNDRA_WL_CFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

$(OBJS): Makefile metapkg

clean:
	rm -rf $(BUILD) $(DAEMON) $(SCREEN)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS = -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%,$(wildcard tests/unit/*.c))

$(TEST_BUILD)/unit/%: tests/unit/%.c $(wildcard tests/unit/*.h) $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TUNDRA_DEFS) -o $@ $< $(TUNDRA_SCREEN_LIBS) $(TEST_RPATH)

check-unit: $(UNIT_TESTS) $(ART)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $(TEST_ENV) $$t || rc=1; \
		done; exit $$rc

TEST_SCREEN = $(TEST_BUILD)/screen
SCREEN_SRCS = $(patsubst %,src/%.c,screen field paint scene stage power $(COMMON))

$(TEST_SCREEN): $(SCREEN_SRCS) $(HDRS) $(PROTO_SRCS) | $(PROTO_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		$(TUNDRA_WL_CFLAGS) -DICEGATE_TEST -o $@ $(SCREEN_SRCS) $(PROTO_SRCS) \
		$(TUNDRA_SCREEN_LIBS) $(TEST_RPATH)

TEST_DAEMON = $(TEST_BUILD)/tundra-icegate
TEST_TOOLS = $(TEST_BUILD)/tools/ask

$(TEST_DAEMON): $(DAEMON_OBJS:$(BUILD)/%.o=src/%.c) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-DICEGATE_TEST -o $@ $(DAEMON_OBJS:$(BUILD)/%.o=src/%.c) -lpam

$(TEST_BUILD)/tools/%: tests/tools/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -D_GNU_SOURCE -o $@ $<

BOREALIS_DEV ?= $(wildcard ../tundra-borealis)

check: check-unit all $(TEST_DAEMON) $(TEST_SCREEN) $(TEST_TOOLS)
	@./$(DAEMON) --version | grep -qx "tundra-icegate $(VERSION)" && \
		echo "ok - tundra-icegate --version" || \
		{ echo "not ok - tundra-icegate --version"; exit 1; }
	@$(TEST_ENV) BOREALIS_DEV=$(abspath $(BOREALIS_DEV)) sh tests/sys/run.sh

.PHONY: all install uninstall clean check check-unit

PREFIX ?= /usr
SYSCONFDIR ?= /etc
UNITDIR ?= $(PREFIX)/lib/systemd/system
DESTDIR ?=

PAM_FILES = tundra-icegate tundra-icegate-greeter

install: $(DAEMON) $(SCREEN) $(ART)
	install -Dm755 $(DAEMON) $(DESTDIR)$(PREFIX)/bin/$(DAEMON)
	install -Dm755 $(SCREEN) $(DESTDIR)$(PREFIX)/libexec/tundra-icegate/screen
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tundra-icegate/LICENSE
	install -Dm644 data/screen $(DESTDIR)$(PREFIX)/share/tundra/icegate/screen
	for f in $(ART); do \
		install -Dm644 $$f $(DESTDIR)$(PREFIX)/share/tundra/icegate/art/$${f#$(BUILD)/art/} || exit 1; \
	done
	install -d $(DESTDIR)$(UNITDIR)
	sed 's|@BINDIR@|$(PREFIX)/bin|' data/tundra-icegate.service.in \
		>$(DESTDIR)$(UNITDIR)/tundra-icegate.service
	chmod 644 $(DESTDIR)$(UNITDIR)/tundra-icegate.service
	install -Dm644 data/tundra-icegate.sysusers \
		$(DESTDIR)$(PREFIX)/lib/sysusers.d/tundra-icegate.conf
	for f in $(PAM_FILES); do \
		[ -e $(DESTDIR)$(SYSCONFDIR)/pam.d/$$f ] || \
		install -Dm644 data/pam.d/$$f $(DESTDIR)$(SYSCONFDIR)/pam.d/$$f; \
	done

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(DAEMON)
	rm -rf $(DESTDIR)$(PREFIX)/libexec/tundra-icegate
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tundra-icegate
	rm -f $(DESTDIR)$(UNITDIR)/tundra-icegate.service
	rm -f $(DESTDIR)$(PREFIX)/lib/sysusers.d/tundra-icegate.conf
	rm -f $(DESTDIR)$(PREFIX)/share/tundra/icegate/screen
	for f in $(ART); do \
		rm -f $(DESTDIR)$(PREFIX)/share/tundra/icegate/art/$${f#$(BUILD)/art/}; \
	done

