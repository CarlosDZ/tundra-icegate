#ifndef ICEGATE_STAGE_H
#define ICEGATE_STAGE_H

#include <stddef.h>
#include <stdint.h>
#include <tundra/draw.h>

#include "field.h"

#define STAGE_OUT_MS 1000

struct stage;

struct stage_world {
	const struct field *field;
	int battery, charging;
	int hour, minute;
	int leaving, no_in;
	uint64_t now;
};

struct stage *stage_open(const char *const *screens, int nscreens,
                         const char *const *dirs, int ndirs,
                         const struct tdraw_theme *theme, uint64_t now,
                         char *err, size_t errlen);
void stage_free(struct stage *st);
void stage_theme(struct stage *st, const struct tdraw_theme *theme);
int stage_step(struct stage *st, const struct stage_world *w);
int stage_gone(const struct stage *st);
int stage_paint(struct stage *st, struct tdraw_canvas *c, int w, int h,
                const struct stage_world *wd, uint32_t bg);

#endif
