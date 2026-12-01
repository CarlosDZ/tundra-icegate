#include "scene.c"
#include "test.h"

static struct scene s;
static char err[128];

static int parse(const char *t) {
	err[0] = '\0';
	return scene_parse(t, strlen(t), &s, err, sizeof(err));
}

static const char *pick(char prefix, int v) {
	static const char *const names[] = {"base", "h07", "h20", "h00x",
	                                    "h25",  "m00", "m30"};
	return scene_pick(names, 7, prefix, v);
}

int main(void) {
	CHECK(parse("canvas = 480 270\nfont = font\n"
	            "clock {\n\tlayer = sky hour\n\tlayer = hand minute\n"
	            "\tat = 240 60\n\ttext = 240 90\n}\n"
	            "password {\n\tlayer = field\n\tat = 240 150\n"
	            "\ttext = 240 150\n\tnote = 240 175 font-alert\n}\n") == 0,
	      "a screen with a clock in two layers and a password");
	const struct scene_elem *c = &s.part[SCENE_CLOCK];
	CHECK(s.w == 480 && s.h == 270 && c->present && c->nlayers == 2 &&
	          !strcmp(c->layer[0].art, "sky") &&
	          c->layer[0].follow == SCENE_HOUR &&
	          c->layer[1].follow == SCENE_MINUTE && c->at.x == 240 &&
	          c->text.y == 90 && !strcmp(c->font, "font"),
	      "its layers, in order, with what each follows, and the font");
	const struct scene_elem *p = &s.part[SCENE_PASSWORD];
	CHECK(p->layer[0].follow == SCENE_OWN && p->note.set &&
	          !strcmp(p->note_font, "font-alert") &&
	          !s.part[SCENE_BATTERY].present,
	      "the note with its own font; a part not written is not there");
	CHECK(parse("clock {\n}\n") < 0 && !strcmp(err, "line 1: no canvas"),
	      "no canvas, no screen");
	CHECK(parse("canvas = 480 270\nlamp {\n}\n") < 0 &&
	          !strcmp(err, "line 2: unknown part lamp"),
	      "only the four parts");
	CHECK(parse("canvas = 480 270\nuser {\n}\nuser {\n}\n") < 0 &&
	          !strcmp(err, "line 4: twice user"),
	      "each once");
	CHECK(parse("canvas = 480 270\nuser {\n\tlayer = u\n}\n") < 0 &&
	          !strcmp(err, "line 2: no at in user"),
	      "a part with layers says where");
	CHECK(parse("canvas = 480 270\nclock {\n\tat = 481 0\n}\n") < 0 &&
	          parse("canvas = 480 270\nclock {\n\tlayer = a week\n}\n") < 0 &&
	          parse("canvas = 480 270\nclock {\n\tnote = 1 1\n}\n") < 0 &&
	          parse("canvas = 0 270\n") < 0 &&
	          parse("canvas = 480 270\nfont = a/b\n") < 0,
	      "points inside the canvas, hour or minute, notes only for the "
	      "password, and names of toa");
	int k, x, y;
	scene_fit(480, 270, 1920, 1080, &k, &x, &y);
	CHECK(k == 4 && x == 0 && y == 0, "1080p: four times, edge to edge");
	scene_fit(480, 270, 2560, 1440, &k, &x, &y);
	CHECK(k == 5 && x == 80 && y == 45, "1440p: five times, centred");
	scene_fit(480, 270, 400, 200, &k, &x, &y);
	CHECK(k == 1, "never below one");
	CHECK(!strcmp(pick('h', 7), "h07") && !strcmp(pick('h', 19), "h07") &&
	          !strcmp(pick('h', 23), "h20"),
	      "the hour takes the last one at or before it");
	CHECK(!strcmp(pick('h', 3), "h20"), "and before the first, the last of "
	                                    "the day before");
	CHECK(!strcmp(pick('m', 45), "m30") && !scene_pick(NULL, 0, 'h', 5),
	      "the minute the same; none, the base");
	CHECK(!scene_battery(-1, 0) && !strcmp(scene_battery(15, 0), "empty") &&
	          !strcmp(scene_battery(16, 0), "low") &&
	          !strcmp(scene_battery(86, 0), "full") &&
	          !strcmp(scene_battery(50, 1), "charging"),
	      "the states of the battery, as borealis");
	char b[2];
	CHECK(!strcmp(scene_glyph('a', b), "a") &&
	          !strcmp(scene_glyph(':', b), "colon") &&
	          !strcmp(scene_glyph('*', b), "bullet") && !scene_glyph(' ', b),
	      "each character its animation; a space only moves");
	return test_summary();
}
