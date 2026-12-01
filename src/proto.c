#include <string.h>

#include "proto.h"

static int hex(int c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int word(const char **p, const char *end, const char **w, size_t *n) {
	if (*p >= end)
		return 0;
	const char *s = memchr(*p, ' ', (size_t)(end - *p));
	*w = *p;
	*n = (size_t)((s ? s : end) - *p);
	*p = s ? s + 1 : end;
	return *n > 0;
}

static int decode(const char *s, size_t n, char *out, size_t *len) {
	size_t k = 0;
	for (size_t i = 0; i < n; i++) {
		int c = (unsigned char)s[i];
		if (c == '%') {
			int a = i + 2 < n ? hex(s[i + 1]) : -1;
			int b = i + 2 < n ? hex(s[i + 2]) : -1;
			if (a < 0 || b < 0)
				return -1;
			c = a << 4 | b;
			i += 2;
		} else if (c <= ' ' || c == 0x7f) {
			return -1;
		}
		if (!c || k == PROTO_PASS_MAX)
			return -1;
		out[k++] = (char)c;
	}
	out[k] = '\0';
	*len = k;
	return 0;
}

int proto_parse(const char *line, size_t n, struct request *r) {
	const char *p = line, *end = line + n, *w;
	size_t len;
	memset(r, 0, sizeof(*r));
	r->kind = REQ_BAD;
	if (n > PROTO_LINE_MAX || !word(&p, end, &w, &len))
		return -1;
	if (len == 4 && !memcmp(w, "USER", 4) && p == end) {
		r->kind = REQ_USER;
		return 0;
	}
	if (len == 5 && !memcmp(w, "LOGIN", 5)) {
		if (!word(&p, end, &w, &len) || !users_name_ok(w, len))
			return -1;
		memcpy(r->name, w, len);
		if (!word(&p, end, &w, &len) || p != end ||
		    decode(w, len, r->pass, &r->pass_len) < 0)
			return -1;
		r->kind = REQ_LOGIN;
		return 0;
	}
	if (len == 6 && !memcmp(w, "UNLOCK", 6)) {
		if (!word(&p, end, &w, &len) || p != end ||
		    decode(w, len, r->pass, &r->pass_len) < 0)
			return -1;
		r->kind = REQ_UNLOCK;
		return 0;
	}
	return -1;
}

int proto_target(const struct request *r, unsigned caller, unsigned greeter,
                 const struct user *u, int nu) {
	if (r->kind == REQ_LOGIN && caller == greeter)
		return users_find(u, nu, r->name);
	if (r->kind == REQ_UNLOCK && caller != greeter)
		return users_by_uid(u, nu, caller);
	return -1;
}

size_t proto_encode(const char *pass, size_t n, char *out, size_t size) {
	static const char digits[] = "0123456789ABCDEF";
	size_t k = 0;
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)pass[i];
		int plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		            (c >= '0' && c <= '9');
		if (k + (plain ? 1 : 3) >= size)
			return 0;
		if (plain) {
			out[k++] = (char)c;
		} else {
			out[k++] = '%';
			out[k++] = digits[c >> 4];
			out[k++] = digits[c & 15];
		}
	}
	out[k] = '\0';
	return k;
}
