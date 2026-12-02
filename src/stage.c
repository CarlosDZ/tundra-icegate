#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scene.h"
#include "stage.h"

#define STAGE_FONTS 8
#define STAGE_FILE_MAX (4 << 20)
#define STAGE_ANIMS 128
#define STAGE_TEXT 64

enum phase { PH_IN, PH_STATE, PH_OUT, PH_DONE };

struct piece {
	struct tdraw_art *art;
	void *bytes;
	enum phase phase;
	const char *playing;
	int started, played, gone;
};

struct font {
	char name[SCENE_NAME_MAX];
	struct tdraw_art *art;
	void *bytes;
};

struct stage {
	struct scene scene;
	struct piece piece[SCENE_PARTS][SCENE_LAYERS];
	struct font font[STAGE_FONTS];
	int nfonts;
	uint64_t t0;
};

static void *slurp(const char *path, size_t *len) {
	FILE *f = fopen(path, "re");
	char *buf = f ? malloc(STAGE_FILE_MAX) : NULL;
	*len = buf ? fread(buf, 1, STAGE_FILE_MAX, f) : 0;
	if (f)
		fclose(f);
	if (buf && *len == STAGE_FILE_MAX) {
		free(buf);
		buf = NULL;
	}
	return buf;
}

static struct tdraw_art *open_art(const char *name, const char *const *dirs,
                                  int ndirs, const struct tdraw_theme *theme,
                                  void **bytes) {
	for (int i = 0; i < ndirs; i++) {
		char path[512];
		size_t len;
		const char *err = NULL;
		snprintf(path, sizeof(path), "%s/%s.toa", dirs[i], name);
		void *b = slurp(path, &len);
		if (!b)
			continue;
		struct tdraw_art *a = tdraw_art_open(b, len, theme, &err);
		if (a) {
			*bytes = b;
			return a;
		}
		fprintf(stderr, "screen: %s: %s\n", path, err ? err : "broken");
		free(b);
	}
	return NULL;
}

static struct tdraw_art *font_of(struct stage *st, const char *name) {
	for (int i = 0; i < st->nfonts; i++)
		if (!strcmp(st->font[i].name, name))
			return st->font[i].art;
	return NULL;
}

static int want_font(struct stage *st, const char *name,
                     const char *const *dirs, int ndirs,
                     const struct tdraw_theme *theme) {
	if (!name[0] || font_of(st, name))
		return 0;
	if (st->nfonts == STAGE_FONTS)
		return -1;
	struct font *f = &st->font[st->nfonts];
	f->art = open_art(name, dirs, ndirs, theme, &f->bytes);
	if (!f->art)
		return -1;
	memcpy(f->name, name, SCENE_NAME_MAX);
	st->nfonts++;
	return 0;
}

static int load(struct stage *st, const char *path, char *err, size_t n) {
	size_t len;
	char *text = slurp(path, &len);
	if (!text)
		return 1;
	char why[96];
	int r = scene_parse(text, len, &st->scene, why, sizeof(why));
	free(text);
	if (r < 0)
		snprintf(err, n, "%s: %s", path, why);
	return r;
}

struct stage *stage_open(const char *const *screens, int nscreens,
                         const char *const *dirs, int ndirs,
                         const struct tdraw_theme *theme, uint64_t now,
                         char *err, size_t errlen) {
	struct stage *st = calloc(1, sizeof(*st));
	char first[160] = "";
	int ok = 0;
	if (!st) {
		snprintf(err, errlen, "out of memory");
		return NULL;
	}
	for (int i = 0; i < nscreens && !ok; i++) {
		char why[160];
		int r = load(st, screens[i], why, sizeof(why));
		ok = r == 0;
		if (r < 0 && !first[0])
			snprintf(first, sizeof(first), "%s", why);
	}
	if (!ok) {
		snprintf(err, errlen, "%s", first[0] ? first : "no screen to draw");
		free(st);
		return NULL;
	}
	err[0] = '\0';
	if (first[0])
		snprintf(err, errlen, "%s", first);
	const struct scene *sc = &st->scene;
	for (int p = 0; p < SCENE_PARTS; p++) {
		const struct scene_elem *e = &sc->part[p];
		for (int l = 0; l < e->nlayers; l++) {
			struct piece *pc = &st->piece[p][l];
			pc->art = open_art(e->layer[l].art, dirs, ndirs, theme, &pc->bytes);
			if (!pc->art)
				fprintf(stderr, "screen: no drawing %s\n", e->layer[l].art);
		}
		if (e->text.set && want_font(st, e->font, dirs, ndirs, theme) < 0)
			fprintf(stderr, "screen: no font %s\n", e->font);
		if (e->note.set && want_font(st, e->note_font, dirs, ndirs, theme) < 0)
			fprintf(stderr, "screen: no font %s\n", e->note_font);
	}
	if (!font_of(st, sc->part[SCENE_PASSWORD].font)) {
		snprintf(err, errlen, "no font for the password");
		stage_free(st);
		return NULL;
	}
	st->t0 = now;
	return st;
}

void stage_free(struct stage *st) {
	if (!st)
		return;
	for (int p = 0; p < SCENE_PARTS; p++)
		for (int l = 0; l < SCENE_LAYERS; l++) {
			tdraw_art_free(st->piece[p][l].art);
			free(st->piece[p][l].bytes);
		}
	for (int i = 0; i < st->nfonts; i++) {
		tdraw_art_free(st->font[i].art);
		free(st->font[i].bytes);
	}
	free(st);
}

void stage_theme(struct stage *st, const struct tdraw_theme *theme) {
	for (int p = 0; p < SCENE_PARTS; p++)
		for (int l = 0; l < SCENE_LAYERS; l++)
			if (st->piece[p][l].art)
				tdraw_art_theme(st->piece[p][l].art, theme);
	for (int i = 0; i < st->nfonts; i++)
		tdraw_art_theme(st->font[i].art, theme);
}

static int names_of(const struct tdraw_art *a, const char **out, int max) {
	int n = 0;
	const char *s;
	while (n < max && (s = tdraw_art_anim(a, n)))
		out[n++] = s;
	return n;
}

static int has(const struct tdraw_art *a, const char *name) {
	const char *s;
	for (int i = 0; (s = tdraw_art_anim(a, i)); i++)
		if (!strcmp(s, name))
			return 1;
	return 0;
}

static const char *own_state(int part, const struct stage_world *w) {
	switch (part) {
	case SCENE_USER:
		return field_user_state(w->field);
	case SCENE_PASSWORD:
		return field_state(w->field);
	case SCENE_BATTERY:
		return scene_battery(w->battery, w->charging);
	}
	return NULL;
}

static const char *wanted(const struct piece *pc, const struct scene_layer *l,
                          int part, const struct stage_world *w) {
	const char *names[STAGE_ANIMS];
	if (pc->phase == PH_IN)
		return "in";
	if (pc->phase == PH_OUT || pc->phase == PH_DONE)
		return "out";
	if (l->follow == SCENE_HOUR || l->follow == SCENE_MINUTE) {
		int n = names_of(pc->art, names, STAGE_ANIMS);
		return scene_pick(names, n, l->follow == SCENE_HOUR ? 'h' : 'm',
		                  l->follow == SCENE_HOUR ? w->hour : w->minute);
	}
	return own_state(part, w);
}

static int sooner(int a, int b) {
	return a < 0 ? b : b < 0 ? a : a < b ? a : b;
}

int stage_step(struct stage *st, const struct stage_world *w) {
	int next = -1;
	for (int p = 0; p < SCENE_PARTS; p++) {
		const struct scene_elem *e = &st->scene.part[p];
		for (int l = 0; l < e->nlayers; l++) {
			struct piece *pc = &st->piece[p][l];
			if (!pc->art)
				continue;
			if (!pc->started) {
				pc->started = 1;
				pc->phase = !w->no_in && has(pc->art, "in") ? PH_IN : PH_STATE;
			}
			if (w->leaving && pc->phase < PH_OUT) {
				pc->gone = !has(pc->art, "out");
				pc->phase = pc->gone ? PH_DONE : PH_OUT;
			}
			const char *name = wanted(pc, &e->layer[l], p, w);
			if (name && !has(pc->art, name))
				name = NULL;
			int changed = (pc->playing == NULL) != (name == NULL) ||
			              (name && strcmp(pc->playing, name));
			if (!pc->gone && (changed || !pc->played)) {
				tdraw_art_play(pc->art, name, w->now);
				pc->playing = name;
				pc->played = 1;
			}
			int ms = tdraw_art_advance(pc->art, w->now, NULL);
			if (ms < 0 && pc->phase == PH_IN) {
				pc->phase = PH_STATE;
				l--;
				continue;
			}
			if (ms < 0 && pc->phase == PH_OUT)
				pc->phase = PH_DONE;
			next = sooner(next, ms);
		}
	}
	return next;
}

int stage_gone(const struct stage *st) {
	for (int p = 0; p < SCENE_PARTS; p++)
		for (int l = 0; l < st->scene.part[p].nlayers; l++)
			if (st->piece[p][l].art && st->piece[p][l].phase == PH_OUT)
				return 0;
	return 1;
}

static int text(struct stage *st, struct tdraw_canvas *c, const char *font,
                const char *s, struct scene_point at, int k, int ox, int oy,
                uint64_t now) {
	struct tdraw_art *f = font_of(st, font);
	int gw, gh, next = -1;
	size_t n = strlen(s);
	if (!f || !at.set || !n)
		return -1;
	tdraw_art_size(f, &gw, &gh);
	int x = at.x - (int)n * gw / 2, y = at.y - gh / 2;
	for (size_t i = 0; i < n; i++, x += gw) {
		char b[2];
		const char *g = scene_glyph(s[i], b);
		if (!g || tdraw_art_play(f, g, st->t0) < 0)
			continue;
		next = sooner(next, tdraw_art_advance(f, now, NULL));
		tdraw_art(c, f, ox + x * k, oy + y * k, k, 0);
	}
	return next;
}

static int settled(const struct stage *st, int p, int leaving) {
	int any = 0;
	for (int l = 0; l < st->scene.part[p].nlayers; l++) {
		if (!st->piece[p][l].art)
			continue;
		any = 1;
		if (st->piece[p][l].phase != PH_STATE)
			return 0;
	}
	return any || !leaving;
}

int stage_paint(struct stage *st, struct tdraw_canvas *c, int w, int h,
                const struct stage_world *wd, uint32_t bg) {
	const struct scene *sc = &st->scene;
	const struct field *f = wd->field;
	int k, ox, oy, next = -1;
	char buf[STAGE_TEXT];
	scene_fit(sc->w, sc->h, w, h, &k, &ox, &oy);
	tdraw_fill(c, 0, 0, w, h, bg);
	for (int p = 0; p < SCENE_PARTS; p++) {
		const struct scene_elem *e = &sc->part[p];
		if (!e->present || (p == SCENE_BATTERY && wd->battery < 0))
			continue;
		for (int l = 0; l < e->nlayers; l++) {
			struct piece *pc = &st->piece[p][l];
			int aw, ah;
			if (!pc->art)
				continue;
			tdraw_art_size(pc->art, &aw, &ah);
			tdraw_art(c, pc->art, ox + (e->at.x - aw / 2) * k,
			          oy + (e->at.y - ah / 2) * k, k, 0);
		}
		if (!settled(st, p, wd->leaving))
			continue;
		buf[0] = '\0';
		if (p == SCENE_USER)
			snprintf(buf, sizeof(buf), "%s", f->name);
		else if (p == SCENE_CLOCK)
			snprintf(buf, sizeof(buf), "%02d:%02d", wd->hour, wd->minute);
		else if (p == SCENE_BATTERY)
			snprintf(buf, sizeof(buf), "%d%%", wd->battery);
		else if (p == SCENE_PASSWORD) {
			size_t dots = 0;
			for (size_t i = 0; i < f->pass_len; i++)
				dots += ((unsigned char)f->pass[i] & 0xC0) != 0x80;
			if (dots > STAGE_TEXT - 1)
				dots = STAGE_TEXT - 1;
			memset(buf, '*', dots);
			buf[dots] = '\0';
		}
		next = sooner(next,
		              text(st, c, e->font, buf, e->text, k, ox, oy, wd->now));
		if (p == SCENE_PASSWORD && f->note[0])
			next = sooner(next, text(st, c, e->note_font, f->note, e->note, k,
			                         ox, oy, wd->now));
	}
	return next;
}
