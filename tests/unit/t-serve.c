#include "delay.c"
#include "proto.c"
#include "serve.c"
#include "test.h"
#include "users.c"

static struct serve s;
static struct request r;

static struct step ask(const char *line, unsigned caller, long long now) {
	proto_parse(line, strlen(line), &r);
	return serve_ask(&s, &r, caller, now);
}

int main(void) {
	s.greeter = 980;
	s.users[0] = (struct user){"charlie", 1000};
	s.users[1] = (struct user){"ana", 1001};
	s.nusers = 2;
	snprintf(s.last, sizeof(s.last), "ana");

	struct step st = ask("USER", 980, 0);
	CHECK(st.v == V_REPLY && !strcmp(st.reply, "USER ana"),
	      "the login screen gets the last user");
	CHECK(!strcmp(ask("USER", 1000, 0).reply, "DENIED"),
	      "nobody else asks for it");
	CHECK(!strcmp(ask("LOGIN root pw", 980, 0).reply, "DENIED") &&
	          !strcmp(ask("UNLOCK pw", 1000, 0).reply, "DENIED"),
	      "no root, and no unlock before a session");

	st = ask("LOGIN charlie bad", 980, 0);
	CHECK(st.v == V_AUTH && st.user == 0, "a login of a person goes to PAM");
	st = serve_done(&s, &r, 0, 0, 0);
	CHECK(!strcmp(st.reply, "FAIL 0") && !st.start,
	      "the first failure lets him try again");
	ask("LOGIN charlie bad", 980, 0);
	CHECK(!strcmp(serve_done(&s, &r, 0, 0, 0).reply, "FAIL 2"),
	      "the second, after 2 s");
	CHECK(!strcmp(ask("LOGIN charlie good", 980, 1500).reply, "WAIT 1"),
	      "trying before is not even checked");
	st = ask("LOGIN charlie good", 980, 2000);
	CHECK(st.v == V_AUTH, "after the wait it is");
	st = serve_done(&s, &r, 0, 1, 2000);
	CHECK(!strcmp(st.reply, "OK") && st.start && s.phase == PHASE_SESSION &&
	          s.session == 0 && !strcmp(s.last, "charlie"),
	      "the right password starts his session and makes him the last");
	CHECK(!strcmp(ask("LOGIN ana pw", 980, 2000).reply, "DENIED"),
	      "no second login while a session runs");

	CHECK(!strcmp(ask("UNLOCK pw", 1001, 2000).reply, "DENIED"),
	      "another person cannot unlock his session");
	st = ask("UNLOCK pw", 1000, 2000);
	CHECK(st.v == V_AUTH && st.user == 0, "he can");
	st = serve_done(&s, &r, 0, 1, 2000);
	CHECK(!strcmp(st.reply, "OK") && !st.start, "and unlocking starts nothing");
	CHECK(!strcmp(ask("HELLO", 1000, 0).reply, "BAD"), "a bad request");
	return test_summary();
}
