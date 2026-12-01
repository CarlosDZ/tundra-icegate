#include "bdf-write.h"
#include "field.c"
#include "paint.c"
#include "proto.c"
#include "test.h"
#include "users.c"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#define W 400
#define H 200

static const uint8_t BOX[16] = {0xff, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81,
                                0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0xff};
static uint32_t px[W * H];
static char home[128];

static void put(const char *name, const char *text) {
	char p[256];
	snprintf(p, sizeof(p), "%s/.config/tundra/%s", home, name);
	FILE *f = fopen(p, "w");
	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static int has(uint32_t color, int x0, int y0, int x1, int y1) {
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++)
			if (px[y * W + x] == color)
				return 1;
	return 0;
}

int main(void) {
	const char *tmp = getenv("TMPDIR");
	snprintf(home, sizeof(home), "%s/icegate-paint-XXXXXX", tmp ? tmp : "/tmp");
	if (!mkdtemp(home))
		return 1;
	char p[256], conf[300];
	snprintf(p, sizeof(p), "%s/.config", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.config/tundra", home);
	mkdir(p, 0700);
	static struct bdf_glyph g[96];
	for (int i = 0; i < 95; i++)
		g[i] = (struct bdf_glyph){(uint32_t)(32 + i), BOX};
	g[95] = (struct bdf_glyph){0x2022, BOX};
	snprintf(p, sizeof(p), "%s/box.bdf", home);
	bdf_write(p, 8, 16, 12, g, 96);
	snprintf(conf, sizeof(conf), "ui = %s\n", p);
	put("fonts", conf);
	put("theme", "background = 000000\nsurface = 202020\nfocus = 0000ff\n"
	             "text = ffffff\ndim = 808080\nalert = ff0000\n");
	setenv("HOME", home, 1);

	struct look l;
	CHECK(look_load(&l, 16) == 0 && l.line == 16, "the ui font of the theme");
	struct tdraw_canvas *c = tdraw_canvas_new(px, W, H, W * 4);
	struct field f;
	field_init(&f, 0, "ana");
	field_key(&f, KEY_TEXT, "pw", 2);
	paint(c, W, H, &f, &l);
	CHECK(px[0] == 0xff000000u && has(0xff202020u, 100, 90, 300, 110) &&
	          has(0xff0000ffu, 0, 84, W, 86),
	      "the background, and the field with the line of the focus");
	CHECK(has(0xffffffffu, 150, 60, 250, 80),
	      "the login shows the user above the field");
	field_reply(&f, "FAIL 2");
	paint(c, W, H, &f, &l);
	CHECK(has(0xffff0000u, 0, 140, W, 160), "and a failure below, in red");
	field_init(&f, 0, "ana");
	field_key(&f, KEY_TAB, "", 0);
	paint(c, W, H, &f, &l);
	CHECK(!has(0xffffffffu, 0, 40, W, 80) &&
	          has(0xff0000ffu, 150, 52, 250, 68) &&
	          !has(0xff0000ffu, 20, 94, 380, 106),
	      "Tab: no name above but the cursor, and the field waits");
	field_key(&f, KEY_TEXT, "bo", 2);
	paint(c, W, H, &f, &l);
	CHECK(has(0xffffffffu, 150, 52, 250, 68) &&
	          !has(0xffffffffu, 20, 90, 380, 110),
	      "the other name is typed above, where the user goes");
	field_init(&f, 1, "ana");
	paint(c, W, H, &f, &l);
	CHECK(has(0xffffffffu, 150, 60, 250, 80) &&
	          !has(0xff0000ffu, 150, 52, 250, 68),
	      "the lock shows its user above the field too, as the login");
	tdraw_canvas_free(c);
	look_free(&l);
	unlink(p);
	snprintf(p, sizeof(p), "%s/.config/tundra/fonts", home);
	unlink(p);
	snprintf(p, sizeof(p), "%s/.config/tundra/theme", home);
	unlink(p);
	snprintf(p, sizeof(p), "%s/.config/tundra", home);
	rmdir(p);
	snprintf(p, sizeof(p), "%s/.config", home);
	rmdir(p);
	rmdir(home);
	return test_summary();
}
