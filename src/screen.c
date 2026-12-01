#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "cli.h"
#include "ext-session-lock-v1-client-protocol.h"
#include "field.h"
#include "paint.h"
#include "xdg-shell-client-protocol.h"

#define FILE_MAX (1 << 20)
#define SOCKET_PATH "/run/tundra-icegate/icegate.sock"
#define OUTPUTS_MAX 8

struct view {
	struct wl_surface *surface;
	struct xdg_surface *xdg;
	struct xdg_toplevel *top;
	struct ext_session_lock_surface_v1 *lock;
	struct wl_output *output;
	int w, h, ready;
};

static struct {
	struct wl_display *dpy;
	struct wl_compositor *comp;
	struct wl_shm *shm;
	struct xdg_wm_base *wm;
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
	const char *socket;
	int done, failed;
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

static int ask(const char *line, char *reply, size_t size) {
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

static void buffer_release(void *data, struct wl_buffer *b) {
	(void)data;
	wl_buffer_destroy(b);
}

static const struct wl_buffer_listener buffer_listener = {buffer_release};

static void draw(struct view *v) {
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
	if (c) {
		paint(c, v->w, v->h, &s.field, &s.look);
		tdraw_canvas_free(c);
	}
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
	for (int i = 0; i < s.nviews; i++)
		draw(&s.views[i]);
}

static void submit(void) {
	char line[PROTO_LINE_MAX], reply[64];
	if (field_request(&s.field, line, sizeof(line)) < 0)
		return;
	int r = ask(line, reply, sizeof(reply));
	explicit_bzero(line, sizeof(line));
	if (field_reply(&s.field, r < 0 ? "" : reply))
		s.done = 1;
	else
		draw_all();
}

static void key_event(xkb_keysym_t sym, const char *text, size_t n) {
	int ctrl = xkb_state_mod_name_is_active(s.state, XKB_MOD_NAME_CTRL,
	                                        XKB_STATE_MODS_EFFECTIVE) > 0;
	enum key k = KEY_TEXT;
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

static void wm_ping(void *data, struct xdg_wm_base *wm, uint32_t serial) {
	(void)data;
	xdg_wm_base_pong(wm, serial);
}

static const struct xdg_wm_base_listener wm_listener = {wm_ping};

static void global(void *data, struct wl_registry *r, uint32_t name,
                   const char *iface, uint32_t version) {
	(void)data, (void)version;
	if (!strcmp(iface, wl_compositor_interface.name))
		s.comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name))
		s.shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		s.wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(s.wm, &wm_listener, NULL);
	} else if (!strcmp(iface, wl_seat_interface.name) && !s.seat) {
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

static void xdg_configure(void *data, struct xdg_surface *x, uint32_t serial) {
	struct view *v = data;
	xdg_surface_ack_configure(x, serial);
	v->ready = 1;
	draw(v);
}

static const struct xdg_surface_listener xdg_listener = {xdg_configure};

static void top_configure(void *data, struct xdg_toplevel *t, int32_t w,
                          int32_t h, struct wl_array *states) {
	struct view *v = data;
	(void)t, (void)states;
	v->w = w > 0 ? w : 1280;
	v->h = h > 0 ? h : 720;
}

static void top_close(void *data, struct xdg_toplevel *t) {
	(void)data, (void)t;
}

static void top_bounds(void *data, struct xdg_toplevel *t, int32_t w,
                       int32_t h) {
	(void)data, (void)t, (void)w, (void)h;
}

static void top_caps(void *data, struct xdg_toplevel *t,
                     struct wl_array *caps) {
	(void)data, (void)t, (void)caps;
}

static const struct xdg_toplevel_listener top_listener = {
    top_configure, top_close, top_bounds, top_caps};

static void lock_configure(void *data, struct ext_session_lock_surface_v1 *l,
                           uint32_t serial, uint32_t w, uint32_t h) {
	struct view *v = data;
	ext_session_lock_surface_v1_ack_configure(l, serial);
	v->w = (int)w, v->h = (int)h, v->ready = 1;
	draw(v);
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

static int show_login(void) {
	struct view *v = &s.views[s.nviews++];
	v->surface = wl_compositor_create_surface(s.comp);
	v->xdg = xdg_wm_base_get_xdg_surface(s.wm, v->surface);
	v->top = xdg_surface_get_toplevel(v->xdg);
	xdg_surface_add_listener(v->xdg, &xdg_listener, v);
	xdg_toplevel_add_listener(v->top, &top_listener, v);
	xdg_toplevel_set_title(v->top, "icegate");
	xdg_toplevel_set_app_id(v->top, "tundra-icegate");
	xdg_toplevel_set_fullscreen(v->top, NULL);
	wl_surface_commit(v->surface);
	return 0;
}

static int show_lock(void) {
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

static int run(int lock) {
	char reply[64];
	const char *user = NULL;
	s.socket = setting("ICEGATE_SOCKET", SOCKET_PATH);
	struct passwd *me = lock ? getpwuid(getuid()) : NULL;
	if (me)
		user = me->pw_name;
	else if (!lock && ask("USER", reply, sizeof(reply)) == 0 &&
	         !strncmp(reply, "USER ", 5) && strcmp(reply + 5, "-"))
		user = reply + 5;
	field_init(&s.field, lock, user);
	if (!lock)
		load_people();
	if (look_load(&s.look, PAINT_SIZE) < 0)
		return 1;
	s.xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	s.dpy = wl_display_connect(NULL);
	if (!s.dpy || !s.xkb) {
		fprintf(stderr, "screen: cannot connect to the Wayland display\n");
		return 1;
	}
	struct wl_registry *reg = wl_display_get_registry(s.dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(s.dpy);
	if (!s.comp || !s.shm || (!lock && !s.wm) ||
	    (lock ? show_lock() : show_login()) < 0)
		return 1;
	while (!s.done && !s.failed && wl_display_dispatch(s.dpy) >= 0)
		;
	if (s.lock && s.done) {
		ext_session_lock_v1_unlock_and_destroy(s.lock);
		wl_display_roundtrip(s.dpy);
	}
	field_wipe(&s.field);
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
		return run(0);
	case CLI_LOCK:
		return run(1);
	default:
		cli_screen_usage(stderr);
		return 2;
	}
}
