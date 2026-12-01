#include "cli.c"
#include "test.h"

static int count(char **argv) {
	int n = 0;
	while (argv[n])
		n++;
	return n;
}

static enum cli_mode daemon(char **argv) {
	return cli_daemon(count(argv), argv);
}
static enum cli_mode screen(char **argv) {
	return cli_screen(count(argv), argv);
}

int main(void) {
	char *none[] = {"tundra-icegate", NULL};
	char *version[] = {"tundra-icegate", "--version", NULL};
	char *help[] = {"tundra-icegate", "-h", NULL};
	char *extra[] = {"tundra-icegate", "now", NULL};
	CHECK(daemon(none) == CLI_RUN, "the daemon runs without arguments");
	CHECK(daemon(version) == CLI_VERSION && daemon(help) == CLI_HELP,
	      "--version and -h");
	CHECK(daemon(extra) == CLI_USAGE, "anything else is a usage error");

	char *login[] = {"screen", "login", NULL};
	char *lock[] = {"screen", "lock", NULL};
	char *bare[] = {"screen", NULL};
	char *both[] = {"screen", "lock", "login", NULL};
	CHECK(screen(login) == CLI_LOGIN && screen(lock) == CLI_LOCK,
	      "the screen shows the login or the lock");
	CHECK(screen(bare) == CLI_USAGE && screen(both) == CLI_USAGE,
	      "and needs exactly one of them");
	return test_summary();
}
