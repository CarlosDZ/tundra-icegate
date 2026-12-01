#include <string.h>

#include "cli.h"

static enum cli_mode common(int argc, char **argv) {
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		return CLI_VERSION;
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))
		return CLI_HELP;
	return CLI_USAGE;
}

enum cli_mode cli_daemon(int argc, char **argv) {
	return argc == 1 ? CLI_RUN : common(argc, argv);
}

enum cli_mode cli_screen(int argc, char **argv) {
	if (argc == 2 && strcmp(argv[1], "login") == 0)
		return CLI_LOGIN;
	if (argc == 2 && strcmp(argv[1], "lock") == 0)
		return CLI_LOCK;
	return common(argc, argv);
}

void cli_daemon_usage(FILE *f) {
	fprintf(f, "usage: tundra-icegate\n"
	           "       tundra-icegate --version\n");
}

void cli_screen_usage(FILE *f) {
	fprintf(f, "usage: screen login|lock\n"
	           "       screen --version\n");
}
