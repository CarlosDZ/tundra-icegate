#include <stdio.h>
#include <string.h>

#include "paint.h"

#define FIELD_LINES 24
#define DOT "\xe2\x80\xa2"

static uint32_t pick(const struct tdraw_theme *t, const char *name,
                     uint32_t fallback) {
	char own[48];
	snprintf(own, sizeof(own), "icegate.%s", name);
	if (!t)
		return fallback;
	return tdraw_theme_color(t, own, tdraw_theme_color(t, name, fallback));
}

int look_load(struct look *l, int size) {
	const char *err;
	struct tdraw_theme *t = tdraw_theme_open();
	if (t && tdraw_theme_load(t, &err) < 0) {
		tdraw_theme_free(t);
		t = NULL;
	}
	l->bg = pick(t, "background", 0xff0f1417);
	l->surface = pick(t, "surface", 0xff1f2529);
	l->focus = pick(t, "focus", 0xff5c96ff);
	l->text = pick(t, "text", 0xffccd2d6);
	l->dim = pick(t, "dim", 0xff889196);
	l->alert = pick(t, "alert", 0xffff1712);
	tdraw_theme_free(t);
	l->font = tdraw_font_open("ui", size, &err);
	if (!l->font) {
		fprintf(stderr, "screen: no ui font: %s\n", err);
		return -1;
	}
	struct tdraw_font_metrics m;
	tdraw_font_metrics(l->font, &m);
	l->line = m.height;
	return 0;
}

void look_free(struct look *l) { tdraw_font_free(l->font); }

static void centered(struct tdraw_canvas *c, const struct look *l, int w, int y,
                     const char *s, uint32_t color) {
	int tw = tdraw_text_width(l->font, s, strlen(s));
	tdraw_text(c, l->font, (w - tw) / 2, y, s, strlen(s), color);
}

static size_t letters(const char *s, size_t n) {
	size_t k = 0;
	for (size_t i = 0; i < n; i++)
		k += ((unsigned char)s[i] & 0xC0) != 0x80;
	return k;
}

void paint(struct tdraw_canvas *c, int w, int h, const struct field *f,
           const struct look *l) {
	int lh = l->line, fw = FIELD_LINES * lh, fh = 2 * lh;
	if (fw > w - 2 * lh)
		fw = w - 2 * lh;
	int x = (w - fw) / 2, y = (h - fh) / 2, pad = lh / 2;
	tdraw_fill(c, 0, 0, w, h, l->bg);
	int nw = tdraw_text_width(l->font, f->name, f->name_len);
	int nx = (w - (nw > 0 ? nw : 0)) / 2, ny = y - 2 * lh;
	tdraw_text(c, l->font, nx, ny, f->name, f->name_len, l->text);
	if (f->naming)
		tdraw_fill(c, nx + (nw > 0 ? nw : 0) + 1, ny + 2, 2, lh - 4, l->focus);
	struct tdraw_pen fill = {l->surface, 0, 1}, line = {l->focus, 1, 1};
	tdraw_rect(c, (float)x, (float)y, (float)fw, (float)fh, 8, &fill);
	tdraw_rect(c, (float)x + 0.5f, (float)y + 0.5f, (float)fw - 1,
	           (float)fh - 1, 7.5f, &line);
	char shown[4 * FIELD_LINES * 3 + 8];
	size_t n = 0;
	size_t dots = letters(f->pass, f->pass_len), most = 2 * FIELD_LINES - 2;
	for (size_t i = 0; i < dots && i < most; i++, n += 3)
		memcpy(shown + n, DOT, 3);
	shown[n] = '\0';
	int ty = y + (fh - lh) / 2;
	tdraw_text(c, l->font, x + pad, ty, shown, n, l->text);
	int cx = x + pad + tdraw_text_width(l->font, shown, n);
	if (!f->naming)
		tdraw_fill(c, cx + 1, ty + 2, 2, lh - 4, l->focus);
	if (f->note[0])
		centered(c, l, w, y + fh + lh, f->note, f->alert ? l->alert : l->dim);
}
