#include <errno.h>
#include <poll.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "cli.h"
#include "ext-session-lock-v1-client-protocol.h"
#include "field.h"
#include "paint.h"
#include "power.h"
#include "stage.h"

#define FILE_MAX (1 << 20)
#define SOCKET_PATH "/run/tundra-icegate/icegate.sock"
#define SCREEN_ETC "/etc/tundra/icegate/screen"
#define ART_ETC "/etc/tundra/icegate/art"
#define OUTPUTS_MAX 8
#define BATTERY_MS 30000
#define ASK_MS 5000

struct view {
	struct wl_surface *surface;
	struct ext_session_lock_surface_v1 *lock;
	struct wl_output *output;
	int w, h, ready;
};

static struct {
	struct wl_display *dpy;
	struct wl_compositor *comp;
	struct wl_shm *shm;
	struct wl_seat *seat;
	struct wl_keyboard *kbd;
	struct ext_session_lock_manager_v1 *locker;
	struct ext_session_lock_v1 *lock;
	struct wl_output *outputs[OUTPUTS_MAX];
	int noutputs;
	struct view views[OUTPUTS_MAX];
	int nviews;
	struct xkb_context *xkb;
	struct xkb_keymap *keymap;
	struct xkb_state *state;
	struct field field;
	struct look look;
	struct stage *stage;
	struct power power;
	const char *socket;
	int asking;
	char asked[64];
	size_t nasked;
	uint64_t ask_at, battery_at, out_at;
	int next, leaving, plain, no_in;
	int lock_mode, done, failed;
} s;

static const char *setting(const char *name, const char *fallback) {
#ifdef ICEGATE_TEST
	const char *v = getenv(name);
	if (v)
		return v;
#else
	(void)name;
#endif
	return fallback;
}

static uint64_t mono_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static int sooner(int a, int b) {
	return a < 0 ? b : b < 0 ? a : a < b ? a : b;
}

static int ask_sync(const char *line, char *reply, size_t size) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	snprintf(a.sun_path, sizeof(a.sun_path), "%s", s.socket);
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	size_t n = 0;
	reply[0] = '\0';
	if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0 ||
	    dprintf(fd, "%s\n", line) < 0) {
		if (fd >= 0)
			close(fd);
		return -1;
	}
	while (n + 1 < size) {
		ssize_t k = read(fd, reply + n, size - 1 - n);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			break;
		n += (size_t)k;
	}
	close(fd);
	reply[n] = '\0';
	char *nl = strchr(reply, '\n');
	if (nl)
		*nl = '\0';
	return n ? 0 : -1;
}

static void world(struct stage_world *w) {
	time_t t = time(NULL);
	struct tm tm;
	localtime_r(&t, &tm);
	w->field = &s.field;
	w->battery = s.power.battery;
	w->charging = s.power.charging;
	w->hour = tm.tm_hour;
	w->minute = tm.tm_min;
	w->leaving = s.leaving;
	w->no_in = s.no_in;
	w->now = mono_ms();
}

static void buffer_release(void *data, struct wl_buffer *b) {
	(void)data;
	wl_buffer_destroy(b);
}

static const struct wl_buffer_listener buffer_listener = {buffer_release};

static void draw(struct view *v, const struct stage_world *w) {
	if (!v->ready || v->w <= 0 || v->h <= 0)
		return;
	int stride = v->w * 4, size = stride * v->h;
	int fd = memfd_create("icegate", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, size) < 0) {
		if (fd >= 0)
			close(fd);
		return;
	}
	uint32_t *px =
	    mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) {
		close(fd);
		return;
	}
	struct tdraw_canvas *c = tdraw_canvas_new(px, v->w, v->h, stride);
	if (c && s.stage)
		s.next =
		    sooner(s.next, stage_paint(s.stage, c, v->w, v->h, w, s.look.bg));
	else if (c)
		paint(c, v->w, v->h, &s.field, &s.look);
	tdraw_canvas_free(c);
	munmap(px, (size_t)size);
	struct wl_shm_pool *pool = wl_shm_create_pool(s.shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, v->w, v->h, stride,
	                                                WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_buffer_add_listener(b, &buffer_listener, NULL);
	wl_surface_attach(v->surface, b, 0, 0);
	wl_surface_damage_buffer(v->surface, 0, 0, v->w, v->h);
	wl_surface_commit(v->surface);
}

static void draw_all(void) {
	struct stage_world w;
	world(&w);
	s.next = s.stage ? stage_step(s.stage, &w) : -1;
	for (int i = 0; i < s.nviews; i++)
		draw(&s.views[i], &w);
}

static void reply(const char *r) {
	if (s.asking >= 0)
		close(s.asking);
	s.asking = -1;
	s.nasked = 0;
	if (!field_reply(&s.field, r)) {
		draw_all();
		return;
	}
	if (!s.stage) {
		s.done = 1;
		return;
	}
	s.leaving = 1;
	s.out_at = mono_ms();
	draw_all();
	if (stage_gone(s.stage))
		s.done = 1;
}

static void submit(void) {
	char line[PROTO_LINE_MAX];
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	if (s.asking >= 0 || field_request(&s.field, line, sizeof(line)) < 0)
		return;
	snprintf(a.sun_path, sizeof(a.sun_path), "%s", s.socket);
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	int ok = fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof(a)) == 0 &&
	         dprintf(fd, "%s\n", line) > 0;
	explicit_bzero(line, sizeof(line));
	if (!ok) {
		if (fd >= 0)
			close(fd);
		reply("");
		return;
	}
	s.asking = fd;
	s.ask_at = mono_ms();
	field_sent(&s.field);
	draw_all();
}

static void read_reply(void) {
	ssize_t k =
	    read(s.asking, s.asked + s.nasked, sizeof(s.asked) - 1 - s.nasked);
	if (k < 0 && errno == EINTR)
		return;
	if (k > 0) {
		s.nasked += (size_t)k;
		if (s.nasked + 1 < sizeof(s.asked) && !memchr(s.asked, '\n', s.nasked))
			return;
	}
	s.asked[s.nasked] = '\0';
	char *nl = strchr(s.asked, '\n');
	if (nl)
		*nl = '\0';
	char r[64];
	snprintf(r, sizeof(r), "%s", s.asked);
	reply(r);
}

static void key_event(xkb_keysym_t sym, const char *text, size_t n) {
	int ctrl = xkb_state_mod_name_is_active(s.state, XKB_MOD_NAME_CTRL,
	                                        XKB_STATE_MODS_EFFECTIVE) > 0;
	enum key k = KEY_TEXT;
	if (s.leaving || s.asking >= 0)
		return;
	if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter)
		k = KEY_ENTER;
	else if (sym == XKB_KEY_BackSpace)
		k = KEY_BACK;
	else if (sym == XKB_KEY_Tab || sym == XKB_KEY_ISO_Left_Tab)
		k = KEY_TAB;
	else if (sym == XKB_KEY_Escape)
		k = KEY_ESC;
	else if (ctrl && (sym == XKB_KEY_u || sym == XKB_KEY_U))
		k = KEY_CLEAR;
	else if (ctrl || !n || (unsigned char)text[0] < 0x20)
		return;
	enum act a = field_key(&s.field, k, text, n);
	if (a == ACT_SEND)
		submit();
	else if (a == ACT_DRAW)
		draw_all();
}

static void kb_keymap(void *data, struct wl_keyboard *k, uint32_t format,
                      int32_t fd, uint32_t size) {
	(void)data, (void)k;
	if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
		close(fd);
		return;
	}
	char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == MAP_FAILED)
		return;
	struct xkb_keymap *km = xkb_keymap_new_from_string(
	    s.xkb, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
	munmap(map, size);
	if (!km)
		return;
	xkb_state_unref(s.state);
	xkb_keymap_unref(s.keymap);
	s.keymap = km;
	s.state = xkb_state_new(km);
}

static void kb_enter(void *data, struct wl_keyboard *k, uint32_t serial,
                     struct wl_surface *surface, struct wl_array *keys) {
	(void)data, (void)k, (void)serial, (void)surface, (void)keys;
}

static void kb_leave(void *data, struct wl_keyboard *k, uint32_t serial,
                     struct wl_surface *surface) {
	(void)data, (void)k, (void)serial, (void)surface;
}

static void kb_key(void *data, struct wl_keyboard *k, uint32_t serial,
                   uint32_t time, uint32_t key, uint32_t st) {
	(void)data, (void)k, (void)serial, (void)time;
	if (!s.state || st != WL_KEYBOARD_KEY_STATE_PRESSED)
		return;
	char text[16];
	xkb_keycode_t code = key + 8;
	xkb_keysym_t sym = xkb_state_key_get_one_sym(s.state, code);
	int n = xkb_state_key_get_utf8(s.state, code, text, sizeof(text));
	key_event(sym, text, n > 0 && n < (int)sizeof(text) ? (size_t)n : 0);
	explicit_bzero(text, sizeof(text));
}

static void kb_mods(void *data, struct wl_keyboard *k, uint32_t serial,
                    uint32_t dep, uint32_t lat, uint32_t lock, uint32_t group) {
	(void)data, (void)k, (void)serial;
	if (s.state)
		xkb_state_update_mask(s.state, dep, lat, lock, 0, 0, group);
}

static void kb_repeat(void *data, struct wl_keyboard *k, int32_t rate,
                      int32_t delay) {
	(void)data, (void)k, (void)rate, (void)delay;
}

static const struct wl_keyboard_listener kb_listener = {
    kb_keymap, kb_enter, kb_leave, kb_key, kb_mods, kb_repeat};

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
	(void)data;
	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !s.kbd) {
		s.kbd = wl_seat_get_keyboard(seat);
		wl_keyboard_add_listener(s.kbd, &kb_listener, NULL);
	}
}

static void seat_name(void *data, struct wl_seat *seat, const char *name) {
	(void)data, (void)seat, (void)name;
}

static const struct wl_seat_listener seat_listener = {seat_caps, seat_name};

static void global(void *data, struct wl_registry *r, uint32_t name,
                   const char *iface, uint32_t version) {
	(void)data, (void)version;
	if (!strcmp(iface, wl_compositor_interface.name))
		s.comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name))
		s.shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_seat_interface.name) && !s.seat) {
		s.seat = wl_registry_bind(r, name, &wl_seat_interface, 5);
		wl_seat_add_listener(s.seat, &seat_listener, NULL);
	} else if (!strcmp(iface, wl_output_interface.name) &&
	           s.noutputs < OUTPUTS_MAX)
		s.outputs[s.noutputs++] =
		    wl_registry_bind(r, name, &wl_output_interface, 1);
	else if (!strcmp(iface, ext_session_lock_manager_v1_interface.name))
		s.locker = wl_registry_bind(r, name,
		                            &ext_session_lock_manager_v1_interface, 1);
}

static void global_remove(void *data, struct wl_registry *r, uint32_t name) {
	(void)data, (void)r, (void)name;
}

static const struct wl_registry_listener registry_listener = {global,
                                                              global_remove};

static void lock_configure(void *data, struct ext_session_lock_surface_v1 *l,
                           uint32_t serial, uint32_t w, uint32_t h) {
	struct view *v = data;
	struct stage_world wd;
	ext_session_lock_surface_v1_ack_configure(l, serial);
	v->w = (int)w, v->h = (int)h, v->ready = 1;
	world(&wd);
	draw(v, &wd);
}

static const struct ext_session_lock_surface_v1_listener lock_surface_listener =
    {lock_configure};

static void locked(void *data, struct ext_session_lock_v1 *l) {
	(void)data, (void)l;
}

static void finished(void *data, struct ext_session_lock_v1 *l) {
	(void)data, (void)l;
	s.failed = 1;
}

static const struct ext_session_lock_v1_listener lock_listener = {locked,
                                                                  finished};

static int show(void) {
	if (!s.locker || !s.noutputs) {
		fprintf(stderr, "screen: the compositor cannot lock\n");
		return -1;
	}
	s.lock = ext_session_lock_manager_v1_lock(s.locker);
	ext_session_lock_v1_add_listener(s.lock, &lock_listener, NULL);
	for (int i = 0; i < s.noutputs; i++) {
		struct view *v = &s.views[s.nviews++];
		v->output = s.outputs[i];
		v->surface = wl_compositor_create_surface(s.comp);
		v->lock =
		    ext_session_lock_v1_get_lock_surface(s.lock, v->surface, v->output);
		ext_session_lock_surface_v1_add_listener(v->lock,
		                                         &lock_surface_listener, v);
	}
	return 0;
}

static char *slurp(const char *path, size_t *len) {
	FILE *f = fopen(path, "re");
	char *buf = f ? malloc(FILE_MAX) : NULL;
	*len = buf ? fread(buf, 1, FILE_MAX, f) : 0;
	if (f)
		fclose(f);
	return buf;
}

static void load_people(void) {
	static struct user u[USERS_MAX];
	size_t pl, sl;
	char *pw = slurp("/etc/passwd", &pl), *sh = slurp("/etc/shells", &sl);
	int n = pw && sh ? users_human(pw, pl, sh, sl, u, USERS_MAX) : 0;
	free(pw);
	free(sh);
	field_people(&s.field, u, n);
}

static void load_stage(void) {
	const char *screens[] = {setting("ICEGATE_SCREEN", SCREEN_ETC),
	                         ICEGATE_SHARE "/screen"};
	const char *dirs[] = {setting("ICEGATE_ART", ART_ETC),
	                      ICEGATE_SHARE "/art"};
	char err[200];
	s.stage = stage_open(screens, 2, dirs, 2, s.look.theme, mono_ms(), err,
	                     sizeof(err));
	if (err[0])
		fprintf(stderr, "screen: %s%s\n", err,
		        s.stage ? "" : "; the plain screen instead");
}

static int wait_ms(void) {
	uint64_t now = mono_ms();
	time_t t = time(NULL);
	int ms = (int)(60 - t % 60) * 1000;
	ms = sooner(ms, s.next);
	ms = sooner(ms, (int)(s.battery_at + BATTERY_MS > now
	                          ? s.battery_at + BATTERY_MS - now
	                          : 0));
	if (s.asking >= 0)
		ms = sooner(
		    ms, (int)(s.ask_at + ASK_MS > now ? s.ask_at + ASK_MS - now : 0));
	if (s.leaving)
		ms = sooner(ms, (int)(s.out_at + STAGE_OUT_MS > now
		                          ? s.out_at + STAGE_OUT_MS - now
		                          : 0));
	return ms;
}

static void tick(void) {
	uint64_t now = mono_ms();
	if (now >= s.battery_at + BATTERY_MS) {
		power_read(setting("ICEGATE_SYS", "/sys"), &s.power);
		s.battery_at = now;
	}
	if (s.asking >= 0 && now >= s.ask_at + ASK_MS)
		reply("");
	if (s.leaving && (stage_gone(s.stage) || now >= s.out_at + STAGE_OUT_MS))
		s.done = 1;
	if (!s.done)
		draw_all();
}

static void loop(void) {
	int fd = wl_display_get_fd(s.dpy);
	while (!s.done && !s.failed) {
		while (wl_display_prepare_read(s.dpy) != 0)
			wl_display_dispatch_pending(s.dpy);
		wl_display_flush(s.dpy);
		struct pollfd p[2] = {{fd, POLLIN, 0}, {s.asking, POLLIN, 0}};
		int r = poll(p, s.asking >= 0 ? 2 : 1, wait_ms());
		if (r > 0 && (p[0].revents & POLLIN)) {
			if (wl_display_read_events(s.dpy) < 0)
				break;
		} else {
			wl_display_cancel_read(s.dpy);
		}
		if (p[0].revents & (POLLERR | POLLHUP))
			break;
		if (wl_display_dispatch_pending(s.dpy) < 0)
			break;
		if (s.asking >= 0 && (p[1].revents & (POLLIN | POLLHUP | POLLERR)))
			read_reply();
		if (r == 0)
			tick();
	}
}

static int run(int lock, int no_in) {
	char r[64];
	const char *user = NULL;
	s.asking = -1;
	s.lock_mode = lock;
	s.no_in = no_in;
	s.socket = setting("ICEGATE_SOCKET", SOCKET_PATH);
	struct passwd *me = lock ? getpwuid(getuid()) : NULL;
	if (me)
		user = me->pw_name;
	else if (!lock && ask_sync("USER", r, sizeof(r)) == 0 &&
	         !strncmp(r, "USER ", 5) && strcmp(r + 5, "-"))
		user = r + 5;
	field_init(&s.field, lock, user);
	if (!lock)
		load_people();
	s.plain = look_load(&s.look, PAINT_SIZE) == 0;
	load_stage();
	if (!s.stage && !s.plain)
		return 1;
	power_read(setting("ICEGATE_SYS", "/sys"), &s.power);
	s.battery_at = mono_ms();
	s.xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	s.dpy = wl_display_connect(NULL);
	if (!s.dpy || !s.xkb) {
		fprintf(stderr, "screen: cannot connect to the Wayland display\n");
		return 1;
	}
	struct wl_registry *reg = wl_display_get_registry(s.dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(s.dpy);
	if (!s.comp || !s.shm || show() < 0)
		return 1;
	loop();
	if (s.lock && s.done && lock) {
		ext_session_lock_v1_unlock_and_destroy(s.lock);
		wl_display_roundtrip(s.dpy);
	}
	field_wipe(&s.field);
	stage_free(s.stage);
	return s.done ? 0 : 1;
}

int main(int argc, char **argv) {
	switch (cli_screen(argc, argv)) {
	case CLI_VERSION:
		printf("tundra-icegate %s\n", TUNDRA_ICEGATE_VERSION);
		return 0;
	case CLI_HELP:
		cli_screen_usage(stdout);
		return 0;
	case CLI_LOGIN:
		return run(0, 0);
	case CLI_LOCK: {
		const char *now = getenv("ICEGATE_NOW");
		return run(1, now && !strcmp(now, "1"));
	}
	default:
		cli_screen_usage(stderr);
		return 2;
	}
}
