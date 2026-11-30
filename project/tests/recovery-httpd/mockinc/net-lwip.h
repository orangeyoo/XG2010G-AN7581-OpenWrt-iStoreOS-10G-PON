#ifndef MOCK_NET_LWIP_H
#define MOCK_NET_LWIP_H
struct netif;
struct udevice;
int net_lwip_rx(struct udevice *udev, struct netif *netif);
int net_lwip_eth_start(void);
void net_lwip_eth_stop(void);
struct netif *net_lwip_new_netif(struct udevice *udev);
void net_lwip_remove_netif(struct netif *netif);
#endif
