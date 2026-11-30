/* SPDX-License-Identifier: GPL-2.0+ */
/* Host mock implementations for the httpd.c application-layer suite.
 * Test simulation only; see test_httpd.c for the "not full lwIP" caveat. */
#include "mock_uboot.h"
#include <asm/global_data.h>
#include <dm/device.h>
#include <dm/ofnode.h>
#include <linux/types.h>
#include <lwip/arch.h>
#include <lwip/pbuf.h>
#include <part.h>
#include <stdio_dev.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct netif;

/* global data */
static struct global_data mock_gd = {
	0, 0x80000000UL, 0x40000000UL, 0xBF000000UL,
};
struct global_data *gd = &mock_gd;

/* env store */
static char env_keys[32][24];
static char env_vals[32][48];
static int env_n;

static int env_find(const char *name)
{
	int i;

	for (i = 0; i < env_n; i++)
		if (!strcmp(env_keys[i], name))
			return i;
	return -1;
}

char *env_get(const char *name)
{
	int i = env_find(name);
	return i < 0 ? NULL : env_vals[i];
}

int env_set(const char *name, const char *value)
{
	int i = env_find(name);

	if (i < 0) {
		if (env_n >= 32)
			return -1;
		i = env_n++;
		snprintf(env_keys[i], sizeof(env_keys[i]), "%s", name);
	}
	snprintf(env_vals[i], sizeof(env_vals[i]), "%s", value ? value : "");
	return 0;
}

int env_set_hex(const char *name, unsigned long value)
{
	char buf[24];

	snprintf(buf, sizeof(buf), "%lx", value);
	return env_set(name, buf);
}

unsigned long env_get_ulong(const char *name, int base, unsigned long def)
{
	char *s = env_get(name), *end;
	unsigned long v;

	if (!s || !*s)
		return def;
	v = strtoul(s, &end, base);
	return *end ? def : v;
}

int env_save(void) { return 0; }

/* console / stdio */
static struct stdio_dev mock_serial[3];
struct stdio_dev *stdio_devices[3];

int console_assign(int dev, const char *name)
{
	(void)dev;
	(void)name;
	return 0;
}

int stdio_register(struct stdio_dev *dev) { (void)dev; return 0; }
struct stdio_dev *stdio_get_by_name(const char *name) { (void)name; return NULL; }

/* commands */
char mock_last_command[256];
int run_command(const char *cmd, int flag)
{
	(void)flag;
	snprintf(mock_last_command, sizeof(mock_last_command), "%s", cmd);
	return 0;
}

int run_commandf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(mock_last_command, sizeof(mock_last_command), fmt, ap);
	va_end(ap);
	return 0;
}

int ctrlc(void) { return 0; }
void clear_ctrlc(void) { }

/* leds */
unsigned long mock_led_on_calls, mock_led_blink_calls;
void led_activity_on(void) { mock_led_on_calls++; }
void led_activity_blink(void) { mock_led_blink_calls++; }

/* memory mapping: the fake DRAM upload window gets real host backing */
#define MOCK_RAM_BASE 0x90000000UL
#define MOCK_RAM_SIZE (16u * 1024 * 1024)
static unsigned char mock_ram[MOCK_RAM_SIZE];

void *map_sysmem(phys_addr_t addr, size_t len)
{
	if (addr >= MOCK_RAM_BASE &&
	    len <= MOCK_RAM_SIZE &&
	    (unsigned long long)addr - MOCK_RAM_BASE <=
	    (unsigned long long)(MOCK_RAM_SIZE - len))
		return mock_ram + (addr - MOCK_RAM_BASE);
	return (void *)(uintptr_t)addr;
}

void unmap_sysmem(const void *vaddr) { (void)vaddr; }
void *malloc_cache_aligned(size_t n) { return malloc(n); }

/* string helpers absent from glibc */
size_t strlcpy(char *dst, const char *src, size_t size)
{
	size_t n = strlen(src);

	if (size) {
		size_t c = n < size - 1 ? n : size - 1;
		memcpy(dst, src, c);
		dst[c] = 0;
	}
	return n;
}

size_t strlcat(char *dst, const char *src, size_t size)
{
	size_t d = strlen(dst);

	return d + strlcpy(dst + (d < size ? d : size), src,
			   d < size ? size - d : 0);
}

static unsigned long long mock_strtoull_base(const char *cp, char **endp,
					     int base)
{
	unsigned long long v = 0;
	int digits = 0;

	while (*cp == ' ' || (*cp >= 9 && *cp <= 13))
		cp++;
	if ((base == 0 || base == 16) && cp[0] == '0' &&
	    (cp[1] == 'x' || cp[1] == 'X')) {
		cp += 2;
		base = 16;
	}
	if (base == 0)
		base = 10;
	for (;;) {
		int d = -1;
		if (*cp >= '0' && *cp <= '9')
			d = *cp - '0';
		else if (*cp >= 'a' && *cp <= 'f')
			d = *cp - 'a' + 10;
		else if (*cp >= 'A' && *cp <= 'F')
			d = *cp - 'A' + 10;
		if (d < 0 || d >= base)
			break;
		v = v * (unsigned long long)base + (unsigned long long)d;
		cp++;
		digits++;
	}
	if (endp)
		*endp = (char *)(digits ? cp : NULL);
	return v;
}

unsigned long simple_strtoul(const char *cp, char **endp, int base)
{
	return (unsigned long)mock_strtoull_base(cp, endp, base);
}

unsigned long long simple_strtoull(const char *cp, char **endp, int base)
{
	return mock_strtoull_base(cp, endp, base);
}

int hex_to_bin(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* lmb (only reachable with flash-all state, which the recovery build never
 * sets; stubs keep the link complete) */
int lmb_alloc_mem(int type, size_t align, phys_addr_t *base, size_t size,
		  unsigned long flags)
{
	(void)type; (void)align; (void)base; (void)size; (void)flags;
	return -1;
}

void lmb_free(phys_addr_t base, size_t size, unsigned long flags)
{
	(void)base; (void)size; (void)flags;
}

/* network: counters plus an optional RX hook so tests can prove what the
 * pump does (and probe reentrancy exactly where lwIP would call back) */
unsigned long mock_net_rx_calls;
static void (*mock_net_rx_hook_fn)(void);

int net_lwip_rx(struct udevice *udev, struct netif *netif)
{
	(void)udev; (void)netif;
	mock_net_rx_calls++;
	if (mock_net_rx_hook_fn)
		mock_net_rx_hook_fn();
	return 0;
}

void mock_net_rx_hook(void (*fn)(void)) { mock_net_rx_hook_fn = fn; }

int net_lwip_eth_start(void) { return 0; }
void net_lwip_eth_stop(void) { }
struct netif *net_lwip_new_netif(struct udevice *udev)
{
	(void)udev;
	return (struct netif *)1;
}
void net_lwip_remove_netif(struct netif *netif) { (void)netif; }

int uboot_httpd_dhcp_start(struct netif *netif) { (void)netif; return 0; }
void uboot_httpd_dhcp_stop(void) { }
void httpd_init(void) { }
void httpd_stop(void) { }

struct udevice *eth_get_dev(void) { return (struct udevice *)1; }

/* pbuf */
u16_t pbuf_copy_partial(struct pbuf *p, void *dataptr, u16_t len, u16_t offset)
{
	size_t avail;

	if (!p || offset >= p->len)
		return 0;
	avail = p->len - offset;
	if (len > avail)
		len = (u16_t)avail;
	memcpy(dataptr, (unsigned char *)p->payload + offset, len);
	return len;
}

u8_t pbuf_free(struct pbuf *p)
{
	if (!p)
		return 0;
	free(p->payload);
	free(p);
	return 1;
}

/* misc */
const char version_string[] = "XG2010G host-mock";
const unsigned char httpd_page[] = "XG2010G mock page";
const size_t httpd_page_size = sizeof(httpd_page) - 1;

int blk_get_device_by_str(const char *ifname, const char *dev_str,
			  struct blk_desc **desc)
{
	(void)ifname; (void)dev_str; (void)desc;
	return -1;
}

ofnode ofnode_root(void) { ofnode n = {1}; return n; }
ofnode ofnode_by_compatible(ofnode from, const char *compatible)
{
	(void)from; (void)compatible;
	return ofnode_null();
}
const char *ofnode_read_string(ofnode node, const char *prop)
{
	if (node.id == 1 && !strcmp(prop, "model"))
		return "XG2010G host-mock";
	return NULL;
}
int ofnode_read_u32(ofnode node, const char *prop, unsigned int *out)
{
	(void)node; (void)prop; (void)out;
	return -1;
}

static void mock_stdio_init(void) __attribute__((constructor));
static void mock_stdio_init(void)
{
	int i;

	for (i = 0; i < 3; i++) {
		snprintf(mock_serial[i].name, sizeof(mock_serial[i].name),
			 "serial");
		mock_serial[i].flags = DEV_FLAGS_OUTPUT;
		stdio_devices[i] = &mock_serial[i];
	}
}
