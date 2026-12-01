#include <stdio.h>

#include "cli.h"

int main(int argc, char **argv) {
	switch (cli_daemon(argc, argv)) {
	case CLI_VERSION:
		printf("tundra-icegate %s\n", TUNDRA_ICEGATE_VERSION);
		return 0;
	case CLI_HELP:
		cli_daemon_usage(stdout);
		return 0;
	case CLI_RUN:
		fprintf(stderr, "tundra-icegate: nothing to run yet\n");
		return 1;
	default:
		cli_daemon_usage(stderr);
		return 2;
	}
}
