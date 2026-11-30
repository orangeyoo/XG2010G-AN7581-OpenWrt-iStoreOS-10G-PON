#ifndef MOCK_LINUX_KERNEL_H
#define MOCK_LINUX_KERNEL_H
#include <linux/types.h>
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#define min_t(t, a, b) ((t)((a) < (b) ? (a) : (b)))
#define round_down(x, y) (((x)) & ~((y) - 1))
#define __is_defined(x) ___is_defined(x)
#define ___is_defined(x) ____is_defined(x)
#define ____is_defined(x) ____is_defined_##x
#define ____is_defined_CONFIG_MTD 1
#define ____is_defined_CONFIG_MMC 0
#define ____is_defined_CONFIG_CMD_UBI 0
#define IS_ENABLED(option) __is_defined(option)
#define CONFIG_IS_ENABLED(option) IS_ENABLED(CONFIG_##option)
#endif
