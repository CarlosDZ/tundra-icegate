CC = gcc
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTUNDRA_ICEGATE_VERSION=\"$(VERSION)\"
TUNDRA_INC  = -Isrc

CFLAGS ?= -Wall -Wextra -O2

DAEMON = tundra-icegate
SCREEN = icegate-screen

BUILD = build
SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)
COMMON = cli proto users
DAEMON_OBJS = $(patsubst %,$(BUILD)/%.o,daemon auth session sock serve delay $(COMMON))
SCREEN_OBJS = $(patsubst %,$(BUILD)/%.o,screen $(COMMON))

all: $(DAEMON) $(SCREEN)

$(DAEMON): $(DAEMON_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ -lpam

$(SCREEN): $(SCREEN_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-MMD -MP -c $< -o $@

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
		$(TUNDRA_DEFS) -o $@ $<

check-unit: $(UNIT_TESTS)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $$t || rc=1; done; \
		exit $$rc

TEST_DAEMON = $(TEST_BUILD)/tundra-icegate
TEST_TOOLS = $(TEST_BUILD)/tools/ask

$(TEST_DAEMON): $(DAEMON_OBJS:$(BUILD)/%.o=src/%.c) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-DICEGATE_TEST -o $@ $(DAEMON_OBJS:$(BUILD)/%.o=src/%.c) -lpam

$(TEST_BUILD)/tools/%: tests/tools/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -D_GNU_SOURCE -o $@ $<

check: check-unit all $(TEST_DAEMON) $(TEST_TOOLS)
	@./$(DAEMON) --version | grep -qx "tundra-icegate $(VERSION)" && \
		echo "ok - tundra-icegate --version" || \
		{ echo "not ok - tundra-icegate --version"; exit 1; }
	@sh tests/sys/run.sh

.PHONY: all install uninstall clean check check-unit

PREFIX ?= /usr
DESTDIR ?=

install: $(DAEMON) $(SCREEN)
	install -Dm755 $(DAEMON) $(DESTDIR)$(PREFIX)/bin/$(DAEMON)
	install -Dm755 $(SCREEN) $(DESTDIR)$(PREFIX)/libexec/tundra-icegate/screen
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tundra-icegate/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(DAEMON)
	rm -rf $(DESTDIR)$(PREFIX)/libexec/tundra-icegate
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tundra-icegate

