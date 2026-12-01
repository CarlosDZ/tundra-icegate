#ifndef ICEGATE_CONSOLE_H
#define ICEGATE_CONSOLE_H

#include <stddef.h>
#include <stdint.h>

uint32_t console_background(const char *theme, size_t len, uint32_t fallback);
int console_blank(uint32_t bg, char *out, size_t size);

#endif
