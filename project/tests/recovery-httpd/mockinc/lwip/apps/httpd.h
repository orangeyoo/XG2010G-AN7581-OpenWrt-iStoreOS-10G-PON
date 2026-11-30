#ifndef MOCK_LWIP_HTTPD_H
#define MOCK_LWIP_HTTPD_H
#include <stdbool.h>
struct netif;
void httpd_init(void);
void httpd_stop(void);
#endif
