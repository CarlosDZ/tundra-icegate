#ifndef ICEGATE_SOCK_H
#define ICEGATE_SOCK_H

#include <stddef.h>

int sock_listen(const char *path);
int sock_peer(int fd, unsigned *uid);
long sock_line(int fd, char *buf, size_t size, int timeout_ms);
void sock_reply(int fd, const char *text);

#endif
