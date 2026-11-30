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
