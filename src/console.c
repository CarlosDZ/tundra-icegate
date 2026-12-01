#include <stdio.h>
#include <string.h>

#include "console.h"

static int hex6(const char *s, size_t n, uint32_t *out) {
	uint32_t v = 0;
	if (n != 6)
		return -1;
	for (size_t i = 0; i < 6; i++) {
		char c = s[i];
		int d = c >= '0' && c <= '9'   ? c - '0'
		        : c >= 'a' && c <= 'f' ? c - 'a' + 10
		        : c >= 'A' && c <= 'F' ? c - 'A' + 10
		                               : -1;
		if (d < 0)
			return -1;
		v = v << 4 | (uint32_t)d;
	}
	*out = v;
	return 0;
}

static size_t trim(const char **s, size_t n) {
	while (n && (**s == ' ' || **s == '\t'))
		(*s)++, n--;
	while (n &&
	       ((*s)[n - 1] == ' ' || (*s)[n - 1] == '\t' || (*s)[n - 1] == '\r'))
		n--;
	return n;
}

uint32_t console_background(const char *theme, size_t len, uint32_t fallback) {
	uint32_t plain = fallback, own = 0;
	int have_own = 0;
	const char *end = theme + len;
	while (theme && theme < end) {
		const char *nl = memchr(theme, '\n', (size_t)(end - theme));
		const char *line_end = nl ? nl : end;
		const char *eq = memchr(theme, '=', (size_t)(line_end - theme));
		if (eq) {
			const char *k = theme, *v = eq + 1;
			size_t kn = trim(&k, (size_t)(eq - theme));
			size_t vn = trim(&v, (size_t)(line_end - v));
			uint32_t c;
			if (hex6(v, vn, &c) == 0) {
				if (kn == 18 && !memcmp(k, "icegate.background", 18))
					own = c, have_own = 1;
				else if (kn == 10 && !memcmp(k, "background", 10))
					plain = c;
			}
		}
		theme = nl ? nl + 1 : end;
	}
	return have_own ? own : plain;
}

int console_blank(uint32_t bg, char *out, size_t size) {
	char seq[64];
	int n = snprintf(seq, sizeof(seq),
	                 "\033]P0%06x\033[0m\033[H\033[2J\033[3J\033[?25l",
	                 (unsigned)(bg & 0xffffff));
	if (n <= 0 || (size_t)n >= size)
		return -1;
	memcpy(out, seq, (size_t)n + 1);
	return n;
}
