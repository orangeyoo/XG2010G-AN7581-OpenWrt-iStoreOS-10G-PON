#ifndef MOCK_CONSOLE_H
#define MOCK_CONSOLE_H
#include <stdio.h>
/* Host-only: glibc defines stdin/stdout/stderr as identity macros over FILE
 * objects; replace them with the U-Boot console device indexes. */
#undef stdin
#undef stdout
#undef stderr
#define stdin 0
#define stdout 1
#define stderr 2
#define STDIO_NAME_LEN 16
int console_assign(int dev, const char *name);
#endif
