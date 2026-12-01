#ifndef ICEGATE_SERVE_H
#define ICEGATE_SERVE_H

#include "delay.h"
#include "proto.h"
#include "users.h"

#define SERVE_REPLY_MAX 64

enum phase { PHASE_GREETER, PHASE_SESSION };
enum verdict { V_REPLY, V_AUTH };

struct serve {
	enum phase phase;
	unsigned greeter;
	struct user users[USERS_MAX];
	int nusers;
	struct delays delays;
	int session;
	char last[USER_NAME_MAX + 1];
};

struct step {
	enum verdict v;
	int user;
	int start;
	char reply[SERVE_REPLY_MAX];
};

struct step serve_ask(struct serve *s, const struct request *r, unsigned caller,
                      long long now);
struct step serve_done(struct serve *s, const struct request *r, int user,
                       int ok, long long now);

#endif
