#ifndef ICEGATE_SESSION_H
#define ICEGATE_SESSION_H

#include <sys/types.h>

struct session_spec {
	const char *service;
	const char *user;
	const char *klass;
	const char *tty;
	int vt;
	char *const *argv;
};

pid_t session_start(const struct session_spec *s);

#endif
