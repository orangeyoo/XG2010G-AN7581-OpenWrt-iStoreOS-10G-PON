#ifndef MOCK_VSPRINTF_H
#define MOCK_VSPRINTF_H
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
unsigned long simple_strtoul(const char *cp, char **endp, int base);
unsigned long long simple_strtoull(const char *cp, char **endp, int base);
int hex_to_bin(char c);
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);
#endif
