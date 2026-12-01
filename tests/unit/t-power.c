#include "power.c"
#include "test.h"

#include <sys/stat.h>
#include <unistd.h>

static char root[64];

static void put(const char *path, const char *text) {
	char p[256];
	FILE *f;
	snprintf(p, sizeof(p), "%s/%s", root, path);
	for (char *c = p + strlen(root) + 1; *c; c++)
		if (*c == '/') {
			*c = '\0';
			mkdir(p, 0700);
			*c = '/';
		}
	if ((f = fopen(p, "w"))) {
		fputs(text, f);
		fclose(f);
	}
}

int main(void) {
	const char *tmp = getenv("TMPDIR");
	struct power p;
	snprintf(root, sizeof(root), "%s/icegate-sys-XXXXXX", tmp ? tmp : "/tmp");
	if (!mkdtemp(root))
		return 1;
	power_read(root, &p);
	CHECK(p.battery == -1 && !p.charging, "no batteries, no battery");
	put("class/power_supply/BAT0/type", "Battery\n");
	put("class/power_supply/BAT0/energy_now", "30\n");
	put("class/power_supply/BAT0/energy_full", "40\n");
	put("class/power_supply/BAT0/status", "Discharging\n");
	put("class/power_supply/hid/type", "Battery\n");
	put("class/power_supply/hid/scope", "Device\n");
	put("class/power_supply/hid/capacity", "5\n");
	power_read(root, &p);
	CHECK(p.battery == 75 && !p.charging,
	      "the battery of the computer, not that of a mouse");
	put("class/power_supply/BAT1/type", "Battery\n");
	put("class/power_supply/BAT1/energy_now", "10\n");
	put("class/power_supply/BAT1/energy_full", "40\n");
	put("class/power_supply/BAT1/status", "Charging\n");
	power_read(root, &p);
	CHECK(p.battery == 50 && p.charging,
	      "two batteries as one, charging if either is");
	char cmd[160];
	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
	if (system(cmd) != 0)
		printf("# cannot remove %s\n", root);
	return test_summary();
}
