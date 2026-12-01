#ifndef ICEGATE_CLI_H
#define ICEGATE_CLI_H

#include <stdio.h>

enum cli_mode {
	CLI_RUN,
	CLI_LOGIN,
	CLI_LOCK,
	CLI_VERSION,
	CLI_HELP,
	CLI_USAGE
};

enum cli_mode cli_daemon(int argc, char **argv);
enum cli_mode cli_screen(int argc, char **argv);
void cli_daemon_usage(FILE *f);
void cli_screen_usage(FILE *f);

#endif
