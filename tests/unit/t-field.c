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
	CHECK(!strcmp(f.name, "ana"), "the last user is already there");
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

	struct user two[2] = {{"ana", 1000}, {"bob", 1001}};
	field_people(&f, two, 2);
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_DRAW && !strcmp(f.name, "bob") &&
	          !f.pass_len && !f.note[0],
	      "Tab goes to the next person, and clears the password");
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_DRAW && !strcmp(f.name, "ana"),
	      "and round again");
	text("Bob 7");
	CHECK(!strcmp(f.name, "ana") && f.pass_len == 5,
	      "what is typed is always the password");
	CHECK(field_key(&f, KEY_ESC, "", 0) == ACT_DRAW && !f.pass_len,
	      "Esc clears it");
	field_people(&f, two, 1);
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_NONE && !strcmp(f.name, "ana"),
	      "with only one person, Tab does nothing");
	field_init(&f, 0, "zoe");
	field_people(&f, two, 2);
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_DRAW && !strcmp(f.name, "ana"),
	      "from someone not listed, Tab starts at the first");
	text("pw");
	CHECK(field_reply(&f, "DENIED") == 0 && !strcmp(f.note, "no such user"),
	      "a name that may not log in");
	text("pw");
	CHECK(field_reply(&f, "OK") == 1 && !f.pass_len, "OK ends the screen");

	field_init(&f, 0, NULL);
	text("pw");
	CHECK(field_key(&f, KEY_ENTER, "", 0) == ACT_NONE &&
	          field_request(&f, line, sizeof(line)) == -1,
	      "with no one to log in, nothing is sent");

	field_init(&f, 1, NULL);
	field_people(&f, two, 2);
	CHECK(field_key(&f, KEY_TAB, "", 0) == ACT_NONE && !f.name_len,
	      "the lock has no Tab");
	text("pw");
	CHECK(field_request(&f, line, sizeof(line)) == 0 &&
	          !strcmp(line, "UNLOCK pw"),
	      "and sends UNLOCK");
	CHECK(field_reply(&f, "") == 0 &&
	          !strcmp(f.note, "icegate does not answer"),
	      "no answer says so");

	field_init(&f, 0, "ana");
	CHECK(!strcmp(field_state(&f), "empty") &&
	          !strcmp(field_user_state(&f), "one"),
	      "the field starts empty, with one person");
	text("pw");
	CHECK(!strcmp(field_state(&f), "typing"), "typing");
	field_sent(&f);
	CHECK(!strcmp(field_state(&f), "checking"), "checking, once sent");
	field_reply(&f, "FAIL 2");
	CHECK(!strcmp(field_state(&f), "wrong"), "wrong, after a failure");
	text("x");
	CHECK(!strcmp(field_state(&f), "typing"), "typing again leaves it");
	field_sent(&f);
	field_reply(&f, "WAIT 1");
	CHECK(!strcmp(field_state(&f), "wait"), "wait, when it came too early");
	field_people(&f, two, 2);
	CHECK(!strcmp(field_user_state(&f), "many"), "many, with two people");
	field_wipe(&f);
	return test_summary();
}
