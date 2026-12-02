#include "field.c"
#include "proto.c"
#include "scene.c"
#include "stage.c"
#include "test.h"
#include "users.c"

#include <sys/stat.h>
#include <unistd.h>

#define W 960
#define H 540

static uint32_t px[W * H];

static int seen(uint32_t color, int x0, int y0, int x1, int y1) {
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++)
			if (px[y * W + x] == color)
				return 1;
	return 0;
}

static void dump(const char *name) {
	const char *dir = getenv("ICEGATE_DUMP");
	char path[256];
	if (!dir)
		return;
	snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	if (!f)
		return;
	fprintf(f, "P6\n%d %d\n255\n", W, H);
	for (int i = 0; i < W * H; i++) {
		unsigned char rgb[3] = {px[i] >> 16 & 0xff, px[i] >> 8 & 0xff,
		                        px[i] & 0xff};
		fwrite(rgb, 1, 3, f);
	}
	fclose(f);
}

int main(void) {
	const char *tmp = getenv("TMPDIR");
	char home[128], p[256];
	snprintf(home, sizeof(home), "%s/icegate-stage-XXXXXX", tmp ? tmp : "/tmp");
	if (!mkdtemp(home))
		return 1;
	snprintf(p, sizeof(p), "%s/.config", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.config/tundra", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.config/tundra/theme", home);
	FILE *t = fopen(p, "w");
	fputs("background = 000000\nsurface = 202020\nborder = 404040\n"
	      "focus = 0000ff\ntext = ffffff\nalert = ff0000\nwarn = ffff00\n"
	      "ok = 00ff00\n",
	      t);
	fclose(t);
	setenv("HOME", home, 1);
	const char *err;
	struct tdraw_theme *theme = tdraw_theme_open();
	CHECK(theme && tdraw_theme_load(theme, &err) >= 0, "the theme");

	const char *screens[] = {"/nonexistent", "data/screen"};
	const char *dirs[] = {"/nonexistent", "build/art"};
	char why[200];
	struct stage *st =
	    stage_open(screens, 2, dirs, 2, theme, 0, why, sizeof(why));
	CHECK(st && !why[0], "the design of icegate, from the second place");
	if (!st)
		return test_summary();
	struct field f;
	field_init(&f, 0, "ana");
	struct stage_world w = {&f, -1, 0, 14, 5, 0, 0, 1000};
	struct tdraw_canvas *c = tdraw_canvas_new(px, W, H, W * 4);
	CHECK(stage_step(st, &w) > 0, "the screen appears with the in of its layers");
	stage_paint(st, c, W, H, &w, 0xff000000u);
	CHECK(!seen(0xff404040u, 224, 318, 736, 346) || !seen(0xffffffffu, 420, 176, 540, 192),
	      "partly drawn at first");
	w.now = 1300;
	stage_step(st, &w);
	stage_paint(st, c, W, H, &w, 0xff000000u);
	dump("empty");
	CHECK(px[0] == 0xff000000u, "the background of the theme");
	CHECK(seen(0xff404040u, 224, 318, 736, 346) &&
	          !seen(0xff0000ffu, 224, 318, 736, 346),
	      "the field, twice its size, with the line of the border");
	CHECK(seen(0xffffffffu, 420, 176, 540, 192), "the time under the sky");
	CHECK(!seen(0xffffffffu, 840, 0, W, 60), "no battery, nothing drawn");
	field_key(&f, KEY_TEXT, "pw", 2);
	w.battery = 80;
	w.now = 2000;
	stage_step(st, &w);
	stage_paint(st, c, W, H, &w, 0xff000000u);
	dump("typing");
	CHECK(seen(0xff0000ffu, 224, 318, 736, 346), "typing, the line of focus");
	CHECK(seen(0xffffffffu, 840, 0, W, 60), "a battery, with its number");
	field_sent(&f);
	field_reply(&f, "FAIL 2");
	w.now = 3000;
	stage_step(st, &w);
	stage_paint(st, c, W, H, &w, 0xff000000u);
	dump("wrong");
	CHECK(seen(0xffff0000u, 224, 318, 736, 346) &&
	          seen(0xffff0000u, 300, 360, 660, 384),
	      "wrong: the line and the note in red");
	w.leaving = 1;
	CHECK(stage_step(st, &w) >= 0 && !stage_gone(st), "leaving plays out");
	w.now = 3300;
	stage_step(st, &w);
	stage_paint(st, c, W, H, &w, 0xff000000u);
	CHECK(stage_gone(st) && !seen(0xff404040u, 0, 0, W, H),
	      "and ends on the plain background");
	stage_free(st);
	st = stage_open(screens, 2, dirs, 2, theme, 0, why, sizeof(why));
	w = (struct stage_world){&f, -1, 0, 14, 5, 0, 1, 4000};
	field_init(&f, 1, "ana");
	stage_step(st, &w);
	stage_paint(st, c, W, H, &w, 0xff000000u);
	CHECK(seen(0xff404040u, 224, 318, 736, 346),
	      "the lock that comes at once is whole from the start");
	tdraw_canvas_free(c);
	stage_free(st);
	tdraw_theme_free(theme);
	unlink(p);
	snprintf(p, sizeof(p), "%s/.config/tundra", home);
	rmdir(p);
	snprintf(p, sizeof(p), "%s/.config", home);
	rmdir(p);
	rmdir(home);
	return test_summary();
}
