#ifndef ICEGATE_PAINT_H
#define ICEGATE_PAINT_H

#include <stdint.h>
#include <tundra/draw.h>

#include "field.h"

#define PAINT_SIZE 24

struct look {
	struct tdraw_theme *theme;
	uint32_t bg, surface, focus, text, dim, alert;
	struct tdraw_font *font;
	int line;
};

int look_load(struct look *l, int size);
void look_free(struct look *l);
void paint(struct tdraw_canvas *c, int w, int h, const struct field *f,
           const struct look *l);

#endif
