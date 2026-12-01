#ifndef ICEGATE_POWER_H
#define ICEGATE_POWER_H

struct power {
	int battery;
	int charging;
};

void power_read(const char *sys, struct power *p);

#endif
