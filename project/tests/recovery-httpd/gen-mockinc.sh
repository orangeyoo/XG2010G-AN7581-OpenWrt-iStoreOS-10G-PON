#!/bin/bash
# Generate the host mock include tree for the HTTP (httpd.c) host suite.
# Target dir is created fresh under project/tests/recovery-httpd/mockinc.
set -euo pipefail
DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$DIR/../../.." && pwd)
OUT="$DIR/mockinc"
UBOOT_INC="${UBOOT_REF_INC:-$ROOT/../uboot-an758x-pbs05/include}"
rm -rf "$OUT"
mkdir -p "$OUT"/{asm,dm,lwip/apps,net,u-boot,linux/mtd,xr_restore}
# The generated forwarders include the real U-Boot headers by a path relative
# to mockinc/net, so the committed files carry no machine-specific location.
REL_INC=$(realpath --relative-to="$OUT/net" "$UBOOT_INC")

cat > "$OUT/asm/global_data.h" <<'EOF'
#ifndef MOCK_GLOBAL_DATA_H
#define MOCK_GLOBAL_DATA_H
struct global_data { unsigned long flags, ram_base, ram_size, start_addr_sp; };
extern struct global_data *gd;
#define DECLARE_GLOBAL_DATA_PTR extern struct global_data *gd
#endif
EOF

cat > "$OUT/command.h" <<'EOF'
#ifndef MOCK_COMMAND_H
#define MOCK_COMMAND_H
#define CMD_RET_SUCCESS 0
#define CMD_RET_FAILURE 1
#define CMD_RET_USAGE 2
int run_command(const char *cmd, int flag);
int run_commandf(const char *fmt, ...);
int ctrlc(void);
void clear_ctrlc(void);
#endif
EOF

cat > "$OUT/console.h" <<'EOF'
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
EOF

cat > "$OUT/cyclic.h" <<'EOF'
#ifndef MOCK_CYCLIC_H
#define MOCK_CYCLIC_H
#include "mock_uboot.h"
#endif
EOF

cat > "$OUT/dm/device.h" <<'EOF'
#ifndef MOCK_DM_DEVICE_H
#define MOCK_DM_DEVICE_H
struct udevice;
#endif
EOF

cat > "$OUT/dm/ofnode.h" <<'EOF'
#ifndef MOCK_OFNODE_H
#define MOCK_OFNODE_H
struct ofnode { long id; };
typedef struct ofnode ofnode;
static inline ofnode ofnode_null(void) { ofnode n = {0}; return n; }
static inline int ofnode_valid(ofnode n) { return n.id != 0; }
ofnode ofnode_root(void);
ofnode ofnode_by_compatible(ofnode from, const char *compatible);
const char *ofnode_read_string(ofnode node, const char *prop);
int ofnode_read_u32(ofnode node, const char *prop, unsigned int *out);
#define ofnode_for_each_subnode(node, parent) \
	for (node = ofnode_null(); (void)(parent), 0; )
#endif
EOF

cat > "$OUT/env.h" <<'EOF'
#ifndef MOCK_ENV_H
#define MOCK_ENV_H
#include <stddef.h>
char *env_get(const char *name);
int env_set(const char *name, const char *value);
int env_set_hex(const char *name, unsigned long value);
unsigned long env_get_ulong(const char *name, int base, unsigned long def);
int env_save(void);
#endif
EOF

cat > "$OUT/hexdump.h" <<'EOF'
/* mock: unused on host */
EOF

cat > "$OUT/image.h" <<'EOF'
/* mock: FIT helpers are compiled out of the recovery build */
EOF

cat > "$OUT/lmb.h" <<'EOF'
#ifndef MOCK_LMB_H
#define MOCK_LMB_H
#include <stddef.h>
#include <linux/types.h>
#define LMB_NONE 0
#define LMB_MEM_ALLOC_MAX 2
int lmb_alloc_mem(int type, size_t align, phys_addr_t *base, size_t size,
		  unsigned long flags);
void lmb_free(phys_addr_t base, size_t size, unsigned long flags);
#endif
EOF

cat > "$OUT/lwip/arch.h" <<'EOF'
#ifndef MOCK_LWIP_ARCH_H
#define MOCK_LWIP_ARCH_H
#include <stdint.h>
typedef uint8_t u8_t;
typedef uint16_t u16_t;
typedef uint32_t u32_t;
typedef uint64_t u64_t;
typedef int err_t;
#define ERR_OK 0
#define ERR_ARG -11
#endif
EOF

cat > "$OUT/lwip/apps/fs.h" <<'EOF'
#ifndef MOCK_LWIP_FS_H
#define MOCK_LWIP_FS_H
#include <lwip/arch.h>
#define FS_READ_EOF -1
#define FS_READ_DELAYED -2
#define FS_FILE_FLAGS_HEADER_INCLUDED 0x01
struct fs_file {
	const char *data;
	int len;
	int index;
	void *pextension;
	u8_t flags;
};
#endif
EOF

cat > "$OUT/lwip/apps/httpd.h" <<'EOF'
#ifndef MOCK_LWIP_HTTPD_H
#define MOCK_LWIP_HTTPD_H
#include <stdbool.h>
struct netif;
void httpd_init(void);
void httpd_stop(void);
#endif
EOF

cat > "$OUT/lwip/pbuf.h" <<'EOF'
#ifndef MOCK_LWIP_PBUF_H
#define MOCK_LWIP_PBUF_H
#include <lwip/arch.h>
struct pbuf {
	struct pbuf *next;
	void *payload;
	u16_t tot_len;
	u16_t len;
};
u16_t pbuf_copy_partial(struct pbuf *p, void *dataptr, u16_t len, u16_t offset);
u8_t pbuf_free(struct pbuf *p);
#endif
EOF

cat > "$OUT/malloc.h" <<'EOF'
#ifndef MOCK_MALLOC_H
#define MOCK_MALLOC_H
#include <stdlib.h>
#endif
EOF

cat > "$OUT/mapmem.h" <<'EOF'
#ifndef MOCK_MAPMEM_H
#define MOCK_MAPMEM_H
#include <stddef.h>
#include <linux/types.h>
void *map_sysmem(phys_addr_t addr, size_t len);
void unmap_sysmem(const void *vaddr);
#endif
EOF

cat > "$OUT/mtd.h" <<'EOF'
#ifndef MOCK_MTD_H
#define MOCK_MTD_H
#include "mock_uboot.h"
#endif
EOF

cat > "$OUT/memalign.h" <<'EOF'
#ifndef MOCK_MEMALIGN_H
#define MOCK_MEMALIGN_H
#include <stdlib.h>
void *malloc_cache_aligned(size_t n);
#endif
EOF

cat > "$OUT/net/httpd-json.h" <<EOF
#ifndef MOCK_HTTPD_JSON_H
#define MOCK_HTTPD_JSON_H
/* Reuse the real U-Boot header (read-only reference tree) so the JSON
 * parser semantics under test are production code. Offline host fixture.
 * Preamble supplies what U-Boot's own include web provides there. */
#include <stdbool.h>
#include <string.h>
#include <linux/types.h>
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
/* Default is the reference tree next to the checkout; run-http.sh passes
 * -DUBOOT_REF_HTTPD_JSON when UBOOT_REF_INC points somewhere else. */
#ifndef UBOOT_REF_HTTPD_JSON
#define UBOOT_REF_HTTPD_JSON "$REL_INC/net/httpd-json.h"
#endif
#include UBOOT_REF_HTTPD_JSON
#endif
EOF

cat > "$OUT/net/httpd-jsmn.h" <<EOF
#ifndef MOCK_HTTPD_JSMN_H
#define MOCK_HTTPD_JSMN_H
#ifndef UBOOT_REF_HTTPD_JSMN
#define UBOOT_REF_HTTPD_JSMN "$REL_INC/net/httpd-jsmn.h"
#endif
#include UBOOT_REF_HTTPD_JSMN
#endif
EOF

cat > "$OUT/net/httpd-page.h" <<'EOF'
#ifndef MOCK_HTTPD_PAGE_H
#define MOCK_HTTPD_PAGE_H
#include <stddef.h>
extern const unsigned char httpd_page[];
extern const size_t httpd_page_size;
#endif
EOF

cat > "$OUT/net/httpd.h" <<'EOF'
#ifndef MOCK_NET_HTTPD_H
#define MOCK_NET_HTTPD_H
#include <stdbool.h>
struct netif;
int uboot_httpd_start(bool with_dhcp);
bool uboot_httpd_is_running(void);
int uboot_httpd_dhcp_start(struct netif *netif);
void uboot_httpd_dhcp_stop(void);
#endif
EOF

cat > "$OUT/net.h" <<'EOF'
#ifndef MOCK_NET_H
#define MOCK_NET_H
#include <lwip/arch.h>
struct in_addr { u32_t s_addr; };
struct udevice;
struct udevice *eth_get_dev(void);
#endif
EOF

cat > "$OUT/net-lwip.h" <<'EOF'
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
EOF

cat > "$OUT/part.h" <<'EOF'
#ifndef MOCK_PART_H
#define MOCK_PART_H
struct blk_desc { unsigned long lba, blksz; };
int blk_get_device_by_str(const char *ifname, const char *dev_str,
			  struct blk_desc **desc);
#endif
EOF

cat > "$OUT/stdio_dev.h" <<'EOF'
#ifndef MOCK_STDIO_DEV_H
#define MOCK_STDIO_DEV_H
#define DEV_FLAGS_OUTPUT 1
struct stdio_dev {
	char name[16];
	unsigned int flags;
	void (*putc)(struct stdio_dev *, const char);
	void (*puts)(struct stdio_dev *, const char *);
};
int stdio_register(struct stdio_dev *dev);
struct stdio_dev *stdio_get_by_name(const char *name);
extern struct stdio_dev *stdio_devices[3];
#endif
EOF

cat > "$OUT/timer.h" <<'EOF'
#ifndef MOCK_TIMER_H
#define MOCK_TIMER_H
unsigned long get_timer(unsigned long base);
#endif
EOF

cat > "$OUT/vsprintf.h" <<'EOF'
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
EOF

cat > "$OUT/version_string.h" <<'EOF'
#ifndef MOCK_VERSION_STRING_H
#define MOCK_VERSION_STRING_H
extern const char version_string[];
#endif
EOF

cat > "$OUT/u-boot/crc.h" <<'EOF'
/* mock: CRC users are compiled out of the recovery build */
EOF

cat > "$OUT/linux/ctype.h" <<'EOF'
#ifndef MOCK_LINUX_CTYPE_H
#define MOCK_LINUX_CTYPE_H
#include <ctype.h>
#endif
EOF

cat > "$OUT/linux/err.h" <<'EOF'
#ifndef MOCK_LINUX_ERR_H
#define MOCK_LINUX_ERR_H
#include "mock_uboot.h"
#endif
EOF

cat > "$OUT/linux/kernel.h" <<'EOF'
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
EOF

cat > "$OUT/linux/libfdt.h" <<'EOF'
/* mock: FIT/FDT users are compiled out of the recovery build */
EOF

cat > "$OUT/linux/string.h" <<'EOF'
#ifndef MOCK_LINUX_STRING_H
#define MOCK_LINUX_STRING_H
#include <string.h>
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);
#endif
EOF

cat > "$OUT/linux/types.h" <<'EOF'
#ifndef MOCK_LINUX_TYPES_H
#define MOCK_LINUX_TYPES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <limits.h>
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned long ulong;
typedef unsigned long long phys_addr_t;
typedef unsigned long long phys_size_t;
#endif
EOF

cat > "$OUT/linux/mtd/mtd.h" <<'EOF'
#ifndef MOCK_LINUX_MTD_MTD_H
#define MOCK_LINUX_MTD_MTD_H
#include "mock_uboot.h"
#endif
EOF

cat > "$OUT/xr_restore/xr_restore_adapter.h" <<'EOF'
#ifndef MOCK_XR_RESTORE_FWD_H
#define MOCK_XR_RESTORE_FWD_H
/* Relative path to the tracked recovery adapter header. */
#include "../../../../recovery/integration/xr_restore_adapter.h"
#endif
EOF

cat > "$OUT/led.h" <<'EOF'
#ifndef MOCK_LED_H
#define MOCK_LED_H
void led_activity_on(void);
void led_activity_blink(void);
#endif
EOF

cat > "$OUT/ubi_uboot.h" <<'EOF'
#ifndef MOCK_UBI_UBOOT_H
#define MOCK_UBI_UBOOT_H
/* Minimal types so constant-folded dead UBI references still type-check. */
#include "mock_uboot.h"
struct ubi_volume { char *name; long long used_bytes; };
struct ubi_device {
	struct mtd_info *mtd;
	int vtbl_slots;
	struct ubi_volume **volumes;
};
extern struct ubi_device *ubi_devices[];
#endif
EOF

mkdir -p "$OUT/asm"
cat > "$OUT/asm/unaligned.h" <<'EOF'
/* mock: unaligned-access users are compiled out of the recovery build */
EOF

echo "mockinc tree generated at $OUT"
find "$OUT" -type f | wc -l
