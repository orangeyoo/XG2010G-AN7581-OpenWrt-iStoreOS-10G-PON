#ifndef MOCK_NET_HTTPD_H
#define MOCK_NET_HTTPD_H
#include <stdbool.h>
struct netif;
int uboot_httpd_start(bool with_dhcp);
bool uboot_httpd_is_running(void);
int uboot_httpd_dhcp_start(struct netif *netif);
void uboot_httpd_dhcp_stop(void);
#endif
