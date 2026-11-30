#ifndef MOCK_ENV_H
#define MOCK_ENV_H
#include <stddef.h>
char *env_get(const char *name);
int env_set(const char *name, const char *value);
int env_set_hex(const char *name, unsigned long value);
unsigned long env_get_ulong(const char *name, int base, unsigned long def);
int env_save(void);
#endif
