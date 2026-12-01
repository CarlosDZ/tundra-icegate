#ifndef ICEGATE_PROTO_H
#define ICEGATE_PROTO_H

#include <stddef.h>

#include "users.h"

#define PROTO_LINE_MAX 2048
#define PROTO_PASS_MAX 512

enum req_kind { REQ_USER, REQ_LOGIN, REQ_UNLOCK, REQ_BAD };

struct request {
	enum req_kind kind;
	char name[USER_NAME_MAX + 1];
	char pass[PROTO_PASS_MAX + 1];
	size_t pass_len;
};

int proto_parse(const char *line, size_t n, struct request *r);
int proto_target(const struct request *r, unsigned caller, unsigned greeter,
                 const struct user *u, int nu);
size_t proto_encode(const char *pass, size_t n, char *out, size_t size);

#endif
