#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "scene.h"

static const char *const part_names[SCENE_PARTS] = {"user", "password", "clock",
                                                    "battery"};

static int name_ok(const char *s, size_t n) {
	if (n == 0 || n >= SCENE_NAME_MAX)
		return 0;
	for (size_t i = 0; i < n; i++) {
		char c = s[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		      (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'))
			return 0;
	}
	return 1;
}

static int words(const char *v, char out[3][SCENE_NAME_MAX]) {
	int n = 0;
	while (*v) {
		while (*v == ' ' || *v == '\t')
			v++;
		if (!*v)
			break;
		size_t k = strcspn(v, " \t");
		if (n == 3 || k >= SCENE_NAME_MAX)
			return -1;
		memcpy(out[n], v, k);
		out[n][k] = '\0';
		n++;
		v += k;
	}
	return n;
}

static int number(const char *s, int max, int *out) {
	char *end;
	long v = strtol(s, &end, 10);
	if (end == s || *end || v < 0 || v > max)
		return -1;
	*out = (int)v;
	return 0;
}

static int fail(char *err, size_t n, int line, const char *what,
                const char *key) {
	snprintf(err, n, "line %d: %s%s%s", line, what, *key ? " " : "", key);
	return -1;
}

static int point(const char *v, int max_w, int max_h, struct scene_point *p,
                 char *font) {
	char w[3][SCENE_NAME_MAX];
	int n = words(v, w);
	if (n < 2 || n > (font ? 3 : 2) || number(w[0], max_w, &p->x) ||
	    number(w[1], max_h, &p->y))
		return -1;
	if (n == 3) {
		if (!name_ok(w[2], strlen(w[2])))
			return -1;
		memcpy(font, w[2], SCENE_NAME_MAX);
	}
	p->set = 1;
	return 0;
}

static int layer(const char *v, struct scene_elem *e) {
	char w[3][SCENE_NAME_MAX];
	int n = words(v, w);
	if (n < 1 || n > 2 || e->nlayers == SCENE_LAYERS ||
	    !name_ok(w[0], strlen(w[0])))
		return -1;
	struct scene_layer *l = &e->layer[e->nlayers];
	l->follow = SCENE_OWN;
	if (n == 2 && !strcmp(w[1], "hour"))
		l->follow = SCENE_HOUR;
	else if (n == 2 && !strcmp(w[1], "minute"))
		l->follow = SCENE_MINUTE;
	else if (n == 2)
		return -1;
	memcpy(l->art, w[0], SCENE_NAME_MAX);
	e->nlayers++;
	return 0;
}

static int top(const struct tconf_item *it, struct scene *s) {
	char w[3][SCENE_NAME_MAX];
	if (!strcmp(it->key, "canvas"))
		return words(it->value, w) == 2 &&
		               !number(w[0], SCENE_SIDE_MAX, &s->w) &&
		               !number(w[1], SCENE_SIDE_MAX, &s->h) && s->w && s->h
		           ? 0
		           : -1;
	if (!strcmp(it->key, "font") && name_ok(it->value, it->len)) {
		memcpy(s->font, it->value, it->len + 1);
		return 0;
	}
	return -1;
}

static int item(const struct tconf_item *it, struct scene *s, int part) {
	struct scene_elem *e = &s->part[part];
	if (!strcmp(it->key, "layer"))
		return layer(it->value, e);
	if (!strcmp(it->key, "at"))
		return point(it->value, s->w, s->h, &e->at, NULL);
	if (!strcmp(it->key, "text"))
		return point(it->value, s->w, s->h, &e->text, NULL);
	if (!strcmp(it->key, "note") && part == SCENE_PASSWORD)
		return point(it->value, s->w, s->h, &e->note, e->note_font);
	if (!strcmp(it->key, "font") && name_ok(it->value, it->len)) {
		memcpy(e->font, it->value, it->len + 1);
		return 0;
	}
	return -1;
}

int scene_parse(const char *text, size_t len, struct scene *s, char *err,
                size_t errlen) {
	static struct tconf g;
	int of[TCONF_BLOCKS_MAX], line[SCENE_PARTS] = {0};
	memset(s, 0, sizeof(*s));
	if (tconf_parse(text, len, &g) < 0)
		return fail(err, errlen, g.err_line, g.err, "");
	for (int i = 0; i < g.n; i++)
		if (g.items[i].block < 0 && top(&g.items[i], s) < 0)
			return fail(err, errlen, g.items[i].line, "bad", g.items[i].key);
	if (!s->w)
		return fail(err, errlen, 1, "no", "canvas");
	for (int b = 0; b < g.nblocks; b++) {
		of[b] = -1;
		for (int p = 0; p < SCENE_PARTS; p++)
			if (!strcmp(g.blocks[b].name, part_names[p]))
				of[b] = p;
		if (of[b] < 0)
			return fail(err, errlen, g.blocks[b].line, "unknown part",
			            g.blocks[b].name);
		if (s->part[of[b]].present)
			return fail(err, errlen, g.blocks[b].line, "twice",
			            g.blocks[b].name);
		s->part[of[b]].present = 1;
		line[of[b]] = g.blocks[b].line;
	}
	for (int i = 0; i < g.n; i++) {
		const struct tconf_item *it = &g.items[i];
		if (it->block >= 0 && item(it, s, of[it->block]) < 0)
			return fail(err, errlen, it->line, "bad", it->key);
	}
	for (int p = 0; p < SCENE_PARTS; p++) {
		struct scene_elem *e = &s->part[p];
		if (e->present && e->nlayers && !e->at.set)
			return fail(err, errlen, line[p], "no at in", part_names[p]);
		if (e->present && !e->font[0])
			memcpy(e->font, s->font, SCENE_NAME_MAX);
		if (e->note.set && !e->note_font[0])
			memcpy(e->note_font, e->font, SCENE_NAME_MAX);
	}
	return 0;
}

void scene_fit(int cw, int ch, int sw, int sh, int *scale, int *x, int *y) {
	int a = cw > 0 ? sw / cw : 1, b = ch > 0 ? sh / ch : 1;
	*scale = a < b ? a : b;
	if (*scale < 1)
		*scale = 1;
	*x = (sw - cw * *scale) / 2;
	*y = (sh - ch * *scale) / 2;
}

const char *scene_pick(const char *const *names, int n, char prefix,
                       int value) {
	const char *below = NULL, *top = NULL;
	int below_v = -1, top_v = -1;
	for (int i = 0; i < n; i++) {
		const char *s = names[i];
		if (!s || s[0] != prefix || s[1] < '0' || s[1] > '9' || s[2] < '0' ||
		    s[2] > '9' || s[3])
			continue;
		int v = (s[1] - '0') * 10 + (s[2] - '0');
		if (v > (prefix == 'h' ? 23 : 59))
			continue;
		if (v <= value && v > below_v)
			below = s, below_v = v;
		if (v > top_v)
			top = s, top_v = v;
	}
	return below ? below : top;
}

const char *scene_battery(int percent, int charging) {
	if (percent < 0)
		return NULL;
	if (charging)
		return "charging";
	return percent <= 15   ? "empty"
	       : percent <= 35 ? "low"
	       : percent <= 60 ? "half"
	       : percent <= 85 ? "high"
	                       : "full";
}

const char *scene_glyph(char c, char buf[2]) {
	if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	    (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-') {
		buf[0] = c;
		buf[1] = '\0';
		return buf;
	}
	return c == ':'   ? "colon"
	       : c == '%' ? "percent"
	       : c == ',' ? "comma"
	       : c == '*' ? "bullet"
	                  : NULL;
}
