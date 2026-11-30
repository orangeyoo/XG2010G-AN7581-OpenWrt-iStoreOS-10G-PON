#ifndef MOCK_LINUX_STRING_H
#define MOCK_LINUX_STRING_H
#include <string.h>
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);
#endif
