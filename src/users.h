#ifndef ICEGATE_USERS_H
#define ICEGATE_USERS_H

#include <stddef.h>

#define USER_NAME_MAX 32
#define USERS_MAX 64
#define USER_UID_MIN 1000
#define USER_NOBODY 65534

struct user {
	char name[USER_NAME_MAX + 1];
	unsigned uid;
};

int users_name_ok(const char *s, size_t n);
int users_human(const char *passwd, size_t plen, const char *shells,
                size_t slen, struct user *out, int max);
int users_find(const struct user *u, int n, const char *name);
int users_by_uid(const struct user *u, int n, unsigned uid);
const char *users_default(const struct user *u, int n, const char *last);

#endif
