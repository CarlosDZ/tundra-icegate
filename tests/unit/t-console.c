#include "console.c"
#include "test.h"

static uint32_t bg(const char *s) {
	return console_background(s, strlen(s), 0x123456);
}

int main(void) {
	CHECK(bg("# x\nbackground = 0f1417\ntext = ffffff\n") == 0x0f1417,
	      "the background of the theme");
	CHECK(
	    bg("icegate.background = 202020\nbackground = 0f1417\n") == 0x202020 &&
	        bg("background = 0f1417\nicegate.background = 202020") == 0x202020,
	    "icegate.background goes first, wherever it is");
	CHECK(bg("background = 0f14\nbackground=zz1417\n") == 0x123456 &&
	          bg("") == 0x123456 && bg("backgrounds = 0f1417") == 0x123456,
	      "a broken or missing color leaves the fallback");
	CHECK(bg("\tbackground\t=\t0F1417\r\n") == 0x0f1417,
	      "spaces, tabs and capitals");
	char out[64];
	CHECK(console_blank(0x0f1417, out, sizeof(out)) > 0 &&
	          !strncmp(out, "\033]P00f1417", 10) && strstr(out, "\033[2J") &&
	          strstr(out, "\033[?25l"),
	      "the console blanks in that color, without cursor");
	CHECK(console_blank(0x0f1417, out, 8) == -1,
	      "or not at all if it does not fit");
	return test_summary();
}
