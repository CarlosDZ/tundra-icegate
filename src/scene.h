#ifndef ICEGATE_SCENE_H
#define ICEGATE_SCENE_H

#include <stddef.h>

#define SCENE_NAME_MAX 32
#define SCENE_LAYERS 8
#define SCENE_SIDE_MAX 4096

enum scene_part {
	SCENE_USER,
	SCENE_PASSWORD,
	SCENE_CLOCK,
	SCENE_BATTERY,
	SCENE_PARTS
};
enum scene_follow { SCENE_OWN, SCENE_HOUR, SCENE_MINUTE };

struct scene_point {
	int set, x, y;
};

struct scene_layer {
	char art[SCENE_NAME_MAX];
	enum scene_follow follow;
};

struct scene_elem {
	int present;
	struct scene_layer layer[SCENE_LAYERS];
	int nlayers;
	struct scene_point at, text, note;
	char font[SCENE_NAME_MAX], note_font[SCENE_NAME_MAX];
};

struct scene {
	int w, h;
	char font[SCENE_NAME_MAX];
	struct scene_elem part[SCENE_PARTS];
};

int scene_parse(const char *text, size_t len, struct scene *s, char *err,
                size_t errlen);
void scene_fit(int cw, int ch, int sw, int sh, int *scale, int *x, int *y);
const char *scene_pick(const char *const *names, int n, char prefix, int value);
const char *scene_battery(int percent, int charging);
const char *scene_glyph(char c, char buf[2]);

#endif
