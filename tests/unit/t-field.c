#include "field.c"
#include "proto.c"
#include "test.h"
#include "users.c"

static struct field f;
static char line[2048];

static enum act text(const char *s) {
	return field_key(&f, KEY_TEXT, s, strlen(s));
}

int main(void) {
	field_init(&f, 0, "ana");
	CHECK(!f.naming && !strcmp(f.name, "ana"),
	      "the last user is already there");
	CHECK(field_key(&f, KEY_ENTER, "", 0) == ACT_NONE,
	      "Enter with no password does nothing");
	text("s3 ");
	text("\xc3\xb1");
	CHECK(f.pass_len == 5 && field_key(&f, KEY_ENTER, "", 0) == ACT_SEND,
	      "the password takes any letter, and Enter sends it");
	CHECK(field_request(&f, line, sizeof(line)) == 0 &&
	          !strcmp(line, "LOGIN ana s3%20%C3%B1"),
	      "as LOGIN with the name and the encoded password");
	field_key(&f, KEY_BACK, "", 0);
	CHECK(f.pass_len == 3, "backspace takes a whole letter");
	CHECK(field_reply(&f, "FAIL 2") == 0 && !f.pass_len && f.alert &&
	          !strcmp(f.note, "wrong password, wait 2 s"),
	      "a failure clears the password and says how long to wait");
	text("x");
	CHECK(f.note[0] == '\0', "typing again clears the note");
	CHECK(field_reply(&f, "WAIT 1") == 0 && f.pass_len == 1 &&
	          !strcmp(f.note, "wait 1 s"),
	      "too early keeps the password");

	field_key(&f, KEY_TAB, "", 0);
	CHECK(f.naming && !f.name_len && !f.pass_len,
	      "Tab lets another name be typed, from empty");
	text("Bob 7-x");
	CHECK(!strcmp(f.name, "ob7-x"), "only the letters of a name");
	field_key(&f, KEY_ESC, "", 0);
	CHECK(!f.naming && !strcmp(f.name, "ana"),
	      "Esc goes back to the last user");
	field_key(&f, KEY_TAB, "", 0);
	text("charlie");
	field_key(&f, KEY_ENTER, "", 0);
	CHECK(!f.naming && !strcmp(f.name, "charlie"),
	      "Enter takes the name and goes to the password");
	CHECK(field_reply(&f, "DENIED") == 0 && !strcmp(f.note, "no such user"),
	      "a name that may not log in");
	text("pw");
	CHECK(field_reply(&f, "OK") == 1 && !f.pass_len, "OK ends the screen");

	field_init(&f, 0, NULL);
	CHECK(f.naming, "with no last user, the name comes first");

	field_init(&f, 1, NULL);
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_NONE && !f.naming,
	      "the lock has no Tab");
	text("pw");
	CHECK(field_request(&f, line, sizeof(line)) == 0 &&
	          !strcmp(line, "UNLOCK pw"),
	      "and sends UNLOCK");
	CHECK(field_reply(&f, "") == 0 &&
	          !strcmp(f.note, "icegate does not answer"),
	      "no answer says so");
	field_wipe(&f);
	return test_summary();
}
