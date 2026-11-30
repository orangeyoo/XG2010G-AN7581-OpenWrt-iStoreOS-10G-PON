#ifndef MOCK_NET_H
#define MOCK_NET_H
#include <lwip/arch.h>
struct in_addr { u32_t s_addr; };
struct udevice;
struct udevice *eth_get_dev(void);
#endif
