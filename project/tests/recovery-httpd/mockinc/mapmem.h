#ifndef MOCK_MAPMEM_H
#define MOCK_MAPMEM_H
#include <stddef.h>
#include <linux/types.h>
void *map_sysmem(phys_addr_t addr, size_t len);
void unmap_sysmem(const void *vaddr);
#endif
