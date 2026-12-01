#include <stdio.h>

#include "cli.h"

int main(int argc, char **argv) {
	switch (cli_screen(argc, argv)) {
	case CLI_VERSION:
		printf("tundra-icegate %s\n", TUNDRA_ICEGATE_VERSION);
		return 0;
	case CLI_HELP:
		cli_screen_usage(stdout);
		return 0;
	case CLI_LOGIN:
	case CLI_LOCK:
		fprintf(stderr, "screen: nothing to show yet\n");
		return 1;
	default:
		cli_screen_usage(stderr);
		return 2;
	}
}
