#include <string.h>

#include "users.h"

int users_name_ok(const char *s, size_t n) {
	if (!n || n > USER_NAME_MAX ||
	    !((s[0] >= 'a' && s[0] <= 'z') || s[0] == '_'))
		return 0;
	for (size_t i = 1; i < n; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') ||
		      s[i] == '_' || s[i] == '-'))
			return 0;
	return 1;
}

static const char *line_end(const char *p, const char *end) {
	const char *e = memchr(p, '\n', (size_t)(end - p));
	return e ? e : end;
}

static int shell_ok(const char *sh, size_t n, const char *shells, size_t slen) {
	const char *base = sh;
	for (size_t i = 0; i < n; i++)
		if (sh[i] == '/')
			base = sh + i + 1;
	size_t bn = (size_t)(sh + n - base);
	if (!n || sh[0] != '/' || (bn == 7 && !memcmp(base, "nologin", 7)) ||
	    (bn == 5 && !memcmp(base, "false", 5)))
		return 0;
	for (const char *p = shells, *end = shells + slen; p < end;) {
		const char *e = line_end(p, end);
		if ((size_t)(e - p) == n && !memcmp(p, sh, n))
			return 1;
		p = e + 1;
	}
	return 0;
}

static int field(const char **p, const char *end, const char **f, size_t *n) {
	const char *c = memchr(*p, ':', (size_t)(end - *p));
	*f = *p;
	*n = (size_t)((c ? c : end) - *p);
	*p = c ? c + 1 : end;
	return c != NULL;
}

int users_human(const char *passwd, size_t plen, const char *shells,
                size_t slen, struct user *out, int max) {
	int n = 0;
	for (const char *p = passwd, *end = passwd + plen; p < end && n < max;) {
		const char *e = line_end(p, end), *f[7] = {0}, *q = p;
		size_t len[7] = {0};
		int k = 0;
		while (k < 6 && field(&q, e, &f[k], &len[k]))
			k++;
		if (k == 6) {
			f[6] = q;
			len[6] = (size_t)(e - q);
		}
		p = e + 1;
		if (k < 6 || !users_name_ok(f[0], len[0]) || !len[2] || len[2] > 9)
			continue;
		unsigned long uid = 0;
		int digits = 1;
		for (size_t i = 0; i < len[2]; i++)
			if (f[2][i] < '0' || f[2][i] > '9')
				digits = 0;
			else
				uid = uid * 10 + (unsigned long)(f[2][i] - '0');
		if (!digits || uid < USER_UID_MIN || uid == USER_NOBODY ||
		    !shell_ok(f[6], len[6], shells, slen))
			continue;
		char name[USER_NAME_MAX + 1];
		memcpy(name, f[0], len[0]);
		name[len[0]] = '\0';
		if (users_find(out, n, name) >= 0)
			continue;
		memcpy(out[n].name, name, len[0] + 1);
		out[n].uid = (unsigned)uid;
		n++;
	}
	return n;
}

int users_find(const struct user *u, int n, const char *name) {
	for (int i = 0; i < n; i++)
		if (!strcmp(u[i].name, name))
			return i;
	return -1;
}

int users_by_uid(const struct user *u, int n, unsigned uid) {
	for (int i = 0; i < n; i++)
		if (u[i].uid == uid)
			return i;
	return -1;
}

const char *users_default(const struct user *u, int n, const char *last) {
	if (last && users_find(u, n, last) >= 0)
		return last;
	int best = -1;
	for (int i = 0; i < n; i++)
		if (best < 0 || u[i].uid < u[best].uid)
			best = i;
	return best < 0 ? NULL : u[best].name;
}
