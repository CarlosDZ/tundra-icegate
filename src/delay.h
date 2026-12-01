#ifndef ICEGATE_DELAY_H
#define ICEGATE_DELAY_H

#include "users.h"

struct delay {
	char name[USER_NAME_MAX + 1];
	int fails;
	long long until;
};

struct delays {
	struct delay d[USERS_MAX];
	int n;
};

int delay_after(int fails);
long long delays_wait(const struct delays *d, const char *name, long long now);
long long delays_fail(struct delays *d, const char *name, long long now);
void delays_ok(struct delays *d, const char *name);

#endif
