#include "proto.c"
#include "test.h"
#include "users.c"

static struct request r;

static int parse(const char *s) { return proto_parse(s, strlen(s), &r); }

int main(void) {
	CHECK(parse("USER") == 0 && r.kind == REQ_USER, "USER asks for the user");
	CHECK(parse("LOGIN ana s3cr3t%20x%25") == 0 && r.kind == REQ_LOGIN &&
	          !strcmp(r.name, "ana") && r.pass_len == 9 &&
	          !memcmp(r.pass, "s3cr3t x%", 9),
	      "LOGIN with the name and the password, decoded");
	CHECK(parse("UNLOCK %C3%B1u") == 0 && r.kind == REQ_UNLOCK &&
	          !strcmp(r.pass, "\xc3\xb1u"),
	      "UNLOCK with the password only");
	const char *bad[] = {"",
	                     "USER x",
	                     "LOGIN Ana pw",
	                     "LOGIN ana",
	                     "LOGIN ana a b",
	                     "UNLOCK a%2",
	                     "UNLOCK a%00",
	                     "UNLOCK  pw",
	                     "HELLO",
	                     "UNLOCK a\tb"};
	int all = 1;
	for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++)
		all &= parse(bad[i]) < 0 && r.kind == REQ_BAD;
	CHECK(all, "anything else is refused");

	struct user u[2] = {{"charlie", 1000}, {"ana", 1001}};
	parse("LOGIN ana pw");
	CHECK(proto_target(&r, 980, 980, u, 2) == 1,
	      "the login screen may ask for any person");
	CHECK(proto_target(&r, 1000, 980, u, 2) < 0,
	      "a session may not log anybody in");
	parse("LOGIN root pw");
	CHECK(proto_target(&r, 980, 980, u, 2) < 0, "nor may anybody log root in");
	parse("UNLOCK pw");
	CHECK(proto_target(&r, 1000, 980, u, 2) == 0,
	      "a session unlocks only its own user");
	CHECK(proto_target(&r, 980, 980, u, 2) < 0 &&
	          proto_target(&r, 0, 980, u, 2) < 0,
	      "and the login screen or root unlock nothing");

	char out[64];
	CHECK(proto_encode("a b%\xc3\xb1", 6, out, sizeof(out)) == 14 &&
	          !strcmp(out, "a%20b%25%C3%B1"),
	      "the screen encodes all but letters and digits");
	CHECK(proto_encode("abcdef", 6, out, 4) == 0, "and fails without room");
	return test_summary();
}
