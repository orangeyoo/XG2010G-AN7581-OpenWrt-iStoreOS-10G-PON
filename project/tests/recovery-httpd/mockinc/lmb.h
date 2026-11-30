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
