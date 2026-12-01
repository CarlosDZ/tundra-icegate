#include <stdio.h>
#include <string.h>

#include "field.h"

void field_init(struct field *f, int lock, const char *user) {
	memset(f, 0, sizeof(*f));
	f->lock = lock;
	f->at = -1;
	if (user && users_name_ok(user, strlen(user))) {
		f->name_len = strlen(user);
		memcpy(f->name, user, f->name_len + 1);
	}
}

void field_people(struct field *f, const struct user *u, int n) {
	f->npeople = 0;
	f->at = -1;
	for (int i = 0; i < n && f->npeople < USERS_MAX; i++) {
		memcpy(f->people[f->npeople], u[i].name, sizeof(f->people[0]));
		if (!strcmp(u[i].name, f->name))
			f->at = f->npeople;
		f->npeople++;
	}
}

static void note(struct field *f, const char *text, int alert) {
	snprintf(f->note, sizeof(f->note), "%s", text);
	f->alert = alert;
}

static void clear_pass(struct field *f) {
	explicit_bzero(f->pass, sizeof(f->pass));
	f->pass_len = 0;
}

static void type(struct field *f, const char *text, size_t n) {
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)text[i];
		if (c >= 0x20 && c != 0x7f && f->pass_len < PROTO_PASS_MAX)
			f->pass[f->pass_len++] = (char)c;
	}
}

static void back(struct field *f) {
	while (f->pass_len) {
		unsigned char c = (unsigned char)f->pass[--f->pass_len];
		f->pass[f->pass_len] = '\0';
		if ((c & 0xC0) != 0x80)
			break;
	}
}

static int next_person(struct field *f) {
	if (f->lock || !f->npeople)
		return 0;
	int next = (f->at + 1) % f->npeople;
	if (!strcmp(f->people[next], f->name))
		return 0;
	f->at = next;
	memcpy(f->name, f->people[next], sizeof(f->name));
	f->name_len = strlen(f->name);
	f->note[0] = '\0';
	clear_pass(f);
	return 1;
}

enum act field_key(struct field *f, enum key k, const char *text, size_t n) {
	switch (k) {
	case KEY_TEXT:
		type(f, text, n);
		f->note[0] = '\0';
		f->last = 0;
		return ACT_DRAW;
	case KEY_BACK:
		back(f);
		return ACT_DRAW;
	case KEY_CLEAR:
	case KEY_ESC:
		clear_pass(f);
		return ACT_DRAW;
	case KEY_TAB:
		return next_person(f) ? ACT_DRAW : ACT_NONE;
	case KEY_ENTER:
		return f->pass_len && (f->lock || f->name_len) ? ACT_SEND : ACT_NONE;
	}
	return ACT_NONE;
}

int field_request(const struct field *f, char *line, size_t size) {
	char enc[3 * PROTO_PASS_MAX + 1];
	if (!f->pass_len || (!f->lock && !f->name_len) ||
	    !proto_encode(f->pass, f->pass_len, enc, sizeof(enc)))
		return -1;
	int n = f->lock ? snprintf(line, size, "UNLOCK %s", enc)
	                : snprintf(line, size, "LOGIN %s %s", f->name, enc);
	explicit_bzero(enc, sizeof(enc));
	return n > 0 && (size_t)n < size ? 0 : -1;
}

void field_sent(struct field *f) { f->checking = 1; }

const char *field_state(const struct field *f) {
	return f->checking      ? "checking"
	       : f->last == 'F' ? "wrong"
	       : f->last == 'W' ? "wait"
	       : f->pass_len    ? "typing"
	                        : "empty";
}

const char *field_user_state(const struct field *f) {
	return f->npeople > 1 ? "many" : "one";
}

int field_reply(struct field *f, const char *reply) {
	unsigned wait = 0;
	f->checking = 0;
	f->last = 0;
	if (!strcmp(reply, "OK")) {
		clear_pass(f);
		return 1;
	}
	if (sscanf(reply, "FAIL %u", &wait) == 1) {
		f->last = 'F';
		clear_pass(f);
		char text[FIELD_NOTE_MAX];
		if (wait)
			snprintf(text, sizeof(text), "wrong password, wait %u s", wait);
		else
			snprintf(text, sizeof(text), "wrong password");
		note(f, text, 1);
	} else if (sscanf(reply, "WAIT %u", &wait) == 1) {
		f->last = 'W';
		char text[FIELD_NOTE_MAX];
		snprintf(text, sizeof(text), "wait %u s", wait);
		note(f, text, 1);
	} else if (!strcmp(reply, "DENIED")) {
		clear_pass(f);
		note(f, f->lock ? "not allowed" : "no such user", 1);
	} else {
		note(f, "icegate does not answer", 1);
	}
	return 0;
}

void field_wipe(struct field *f) { explicit_bzero(f, sizeof(*f)); }
