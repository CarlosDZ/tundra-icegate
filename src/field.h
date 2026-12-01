#ifndef ICEGATE_FIELD_H
#define ICEGATE_FIELD_H

#include <stddef.h>

#include "proto.h"
#include "users.h"

#define FIELD_NOTE_MAX 64

enum key { KEY_TEXT, KEY_BACK, KEY_ENTER, KEY_TAB, KEY_ESC, KEY_CLEAR };
enum act { ACT_NONE, ACT_DRAW, ACT_SEND };

struct field {
	int lock;
	int naming;
	char name[USER_NAME_MAX + 1];
	size_t name_len;
	char kept[USER_NAME_MAX + 1];
	char pass[PROTO_PASS_MAX + 1];
	size_t pass_len;
	char note[FIELD_NOTE_MAX];
	int alert;
};

void field_init(struct field *f, int lock, const char *user);
enum act field_key(struct field *f, enum key k, const char *text, size_t n);
int field_request(const struct field *f, char *line, size_t size);
int field_reply(struct field *f, const char *reply);
void field_wipe(struct field *f);

#endif
