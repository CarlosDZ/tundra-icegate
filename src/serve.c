#include <stdio.h>
#include <string.h>

#include "serve.h"

static struct step reply(const char *text) {
	struct step st = {V_REPLY, -1, 0, ""};
	snprintf(st.reply, sizeof(st.reply), "%s", text);
	return st;
}

static long long seconds(long long ms) { return (ms + 999) / 1000; }

struct step serve_ask(struct serve *s, const struct request *r, unsigned caller,
                      long long now) {
	if (r->kind == REQ_BAD)
		return reply("BAD");
	if (r->kind == REQ_USER) {
		if (caller != s->greeter || s->phase != PHASE_GREETER)
			return reply("DENIED");
		const char *name = users_default(s->users, s->nusers, s->last);
		struct step st = reply("");
		snprintf(st.reply, sizeof(st.reply), "USER %s", name ? name : "-");
		return st;
	}
	int user = proto_target(r, caller, s->greeter, s->users, s->nusers);
	if (user < 0 || (r->kind == REQ_LOGIN && s->phase != PHASE_GREETER) ||
	    (r->kind == REQ_UNLOCK &&
	     (s->phase != PHASE_SESSION || user != s->session)))
		return reply("DENIED");
	long long wait = delays_wait(&s->delays, s->users[user].name, now);
	if (wait > 0) {
		struct step st = reply("");
		snprintf(st.reply, sizeof(st.reply), "WAIT %lld", seconds(wait));
		return st;
	}
	struct step st = {V_AUTH, user, 0, ""};
	return st;
}

struct step serve_done(struct serve *s, const struct request *r, int user,
                       int ok, long long now) {
	const char *name = s->users[user].name;
	if (!ok) {
		struct step st = reply("");
		snprintf(st.reply, sizeof(st.reply), "FAIL %lld",
		         seconds(delays_fail(&s->delays, name, now)));
		return st;
	}
	delays_ok(&s->delays, name);
	struct step st = reply("OK");
	if (r->kind == REQ_LOGIN) {
		s->phase = PHASE_SESSION;
		s->session = user;
		snprintf(s->last, sizeof(s->last), "%s", name);
		st.start = 1;
	}
	return st;
}
