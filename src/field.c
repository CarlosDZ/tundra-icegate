#include <stdio.h>
#include <string.h>

#include "field.h"

void field_init(struct field *f, int lock, const char *user) {
	memset(f, 0, sizeof(*f));
	f->lock = lock;
	if (user && users_name_ok(user, strlen(user))) {
		f->name_len = strlen(user);
		memcpy(f->name, user, f->name_len + 1);
	}
	f->naming = !lock && !f->name_len;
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
		if (f->naming) {
			int ok = (c >= 'a' && c <= 'z') || c == '_' ||
			         (f->name_len && ((c >= '0' && c <= '9') || c == '-'));
			if (ok && f->name_len < USER_NAME_MAX) {
				f->name[f->name_len++] = (char)c;
				f->name[f->name_len] = '\0';
			}
		} else if (c >= 0x20 && c != 0x7f && f->pass_len < PROTO_PASS_MAX) {
			f->pass[f->pass_len++] = (char)c;
		}
	}
}

static void back(struct field *f) {
	if (f->naming) {
		if (f->name_len)
			f->name[--f->name_len] = '\0';
		return;
	}
	while (f->pass_len) {
		unsigned char c = (unsigned char)f->pass[--f->pass_len];
		f->pass[f->pass_len] = '\0';
		if ((c & 0xC0) != 0x80)
			break;
	}
}

static void start_naming(struct field *f) {
	memcpy(f->kept, f->name, sizeof(f->kept));
	f->name[0] = '\0';
	f->name_len = 0;
	f->naming = 1;
	clear_pass(f);
}

static void stop_naming(struct field *f, int keep) {
	if (!keep || !f->name_len) {
		memcpy(f->name, f->kept, sizeof(f->name));
		f->name_len = strlen(f->name);
	}
	f->naming = !f->name_len;
}

enum act field_key(struct field *f, enum key k, const char *text, size_t n) {
	switch (k) {
	case KEY_TEXT:
		type(f, text, n);
		f->note[0] = '\0';
		return ACT_DRAW;
	case KEY_BACK:
		back(f);
		return ACT_DRAW;
	case KEY_CLEAR:
		if (f->naming) {
			f->name[0] = '\0';
			f->name_len = 0;
		} else {
			clear_pass(f);
		}
		return ACT_DRAW;
	case KEY_TAB:
		if (f->lock)
			return ACT_NONE;
		if (f->naming)
			stop_naming(f, 1);
		else
			start_naming(f);
		return ACT_DRAW;
	case KEY_ESC:
		if (f->naming)
			stop_naming(f, 0);
		else
			clear_pass(f);
		return ACT_DRAW;
	case KEY_ENTER:
		if (f->naming) {
			stop_naming(f, 1);
			return ACT_DRAW;
		}
		return f->pass_len ? ACT_SEND : ACT_NONE;
	}
	return ACT_NONE;
}

int field_request(const struct field *f, char *line, size_t size) {
	char enc[3 * PROTO_PASS_MAX + 1];
	if (!f->pass_len || !proto_encode(f->pass, f->pass_len, enc, sizeof(enc)))
		return -1;
	int n = f->lock ? snprintf(line, size, "UNLOCK %s", enc)
	                : snprintf(line, size, "LOGIN %s %s", f->name, enc);
	explicit_bzero(enc, sizeof(enc));
	return n > 0 && (size_t)n < size ? 0 : -1;
}

int field_reply(struct field *f, const char *reply) {
	unsigned wait = 0;
	if (!strcmp(reply, "OK")) {
		clear_pass(f);
		return 1;
	}
	if (sscanf(reply, "FAIL %u", &wait) == 1) {
		clear_pass(f);
		char text[FIELD_NOTE_MAX];
		if (wait)
			snprintf(text, sizeof(text), "wrong password, wait %u s", wait);
		else
			snprintf(text, sizeof(text), "wrong password");
		note(f, text, 1);
	} else if (sscanf(reply, "WAIT %u", &wait) == 1) {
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
