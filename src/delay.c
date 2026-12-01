#include <stdio.h>
#include <string.h>

#include "delay.h"

int delay_after(int fails) {
	if (fails <= 1)
		return 0;
	return fails <= 4 ? 2 : 20;
}

static struct delay *find(const struct delays *d, const char *name) {
	for (int i = 0; i < d->n; i++)
		if (!strcmp(d->d[i].name, name))
			return (struct delay *)&d->d[i];
	return NULL;
}

long long delays_wait(const struct delays *d, const char *name, long long now) {
	const struct delay *e = find(d, name);
	return e && e->until > now ? e->until - now : 0;
}

long long delays_fail(struct delays *d, const char *name, long long now) {
	struct delay *e = find(d, name);
	if (!e) {
		if (d->n == USERS_MAX)
			return 0;
		e = &d->d[d->n++];
		snprintf(e->name, sizeof(e->name), "%s", name);
		e->fails = 0;
	}
	if (e->fails < 1000)
		e->fails++;
	e->until = now + 1000LL * delay_after(e->fails);
	return e->until - now;
}

void delays_ok(struct delays *d, const char *name) {
	struct delay *e = find(d, name);
	if (e) {
		*e = d->d[--d->n];
	}
}
