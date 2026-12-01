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
	char name[USER_NAME_MAX + 1];
	size_t name_len;
	char people[USERS_MAX][USER_NAME_MAX + 1];
	int npeople, at;
	char pass[PROTO_PASS_MAX + 1];
	size_t pass_len;
	char note[FIELD_NOTE_MAX];
	int alert;
	int checking, last;
};

void field_init(struct field *f, int lock, const char *user);
void field_people(struct field *f, const struct user *u, int n);
enum act field_key(struct field *f, enum key k, const char *text, size_t n);
int field_request(const struct field *f, char *line, size_t size);
void field_sent(struct field *f);
int field_reply(struct field *f, const char *reply);
const char *field_state(const struct field *f);
const char *field_user_state(const struct field *f);
void field_wipe(struct field *f);

#endif
