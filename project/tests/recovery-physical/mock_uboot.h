#ifndef MOCK_UBOOT_H
#define MOCK_UBOOT_H
/* Host-side mock of the U-Boot MTD/SHA/schedule surface used by
 * xr_restore_adapter.c under XR_HOST_TEST. Test simulation only; it is not
 * a driver and makes no stock-behavior claim beyond what the tests assert:
 * exact physical addressing, erase-before-write (per page, once per erase),
 * bad-block refusal and out-of-bounds detection are enforced as protocol
 * invariants. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int64_t loff_t;

#define MTD_NANDFLASH 4
#define MTD_MLCNANDFLASH 5
#define MTD_WRITEABLE 0x800u
#define MTD_ERASE_DONE 0x08
#define MTD_FAIL_ADDR_UNKNOWN ((uint64_t)0xffffffffffffffffULL)
#define CHUNKSZ_SHA256 (64 * 1024)

struct mtd_info {
    const char *name;
    uint64_t size, offset;
    uint32_t writesize, erasesize;
    int type;
    unsigned int flags;
    int numeraseregions;
    struct mtd_info *parent;
};

struct erase_info {
    struct mtd_info *mtd;
    uint64_t addr, len, fail_addr;
    int state;
};

static inline int mtd_type_is_nand(const struct mtd_info *m)
{
    return m && m->type == MTD_NANDFLASH;
}

static inline int mtd_can_have_bb(const struct mtd_info *m)
{
    (void)m;
    return 1;
}

/* Page-granular written-state model: after an erase every page of a block
 * may be written exactly once; rewriting a page without a new erase of its
 * block is a protocol violation, as is any write to a factory-bad block. */
#define MOCK_MAX_BLOCKS 4096
#define MOCK_MAX_PAGES_PER_BLOCK 64

struct mock_nand_state {
    struct mtd_info dev;
    int layout_ok; /* geometry fits the model */
    unsigned char bad[MOCK_MAX_BLOCKS];
    unsigned char *data[MOCK_MAX_BLOCKS]; /* allocated on first write */
    unsigned char page_written[MOCK_MAX_BLOCKS * MOCK_MAX_PAGES_PER_BLOCK / 8];
    unsigned long erase_calls, write_calls, read_calls, isbad_calls;
    unsigned long erase_per_block[MOCK_MAX_BLOCKS];
    long fail_write_at; /* 1-based global write-call index to fail, 0=off */
    long fail_erase_at; /* 1-based global erase-call index to fail, 0=off */
    int violations;
    char notes[8][80];
    int note_n;
};
extern struct mock_nand_state mock;

void mock_init(uint64_t size, uint32_t page, uint32_t erase);
void mock_release(void);
void mock_mark_bad(uint64_t addr);
void mock_clear_bad(uint64_t addr);
int mock_block_of(uint64_t addr);
const unsigned char *mock_block_data(int block); /* NULL unless fully written */
int mock_block_is_uniform(int block, unsigned char byte);
void mock_fail_write_at(long nth);
void mock_fail_erase_at(long nth);
void mock_note(const char *what);

struct mtd_info *get_mtd_device_nm(const char *name);
void put_mtd_device(struct mtd_info *mtd);
int mtd_block_isbad(struct mtd_info *mtd, loff_t ofs);
int mtd_erase(struct mtd_info *mtd, struct erase_info *e);
int mtd_write(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen,
              const void *buf);
int mtd_read(struct mtd_info *mtd, loff_t from, size_t len, size_t *retlen,
             void *buf);
void sha256_csum_wd(const unsigned char *input, unsigned int ilen,
                    unsigned char *output, unsigned int chunksz);
void schedule(void);

#define IS_ERR(p) ((unsigned long)(const void *)(p) >= (unsigned long)-4096L)
#define PTR_ERR(p) ((long)(const void *)(p))
#define ERR_PTR(e) ((void *)(long)(e))

/* Shared host extras for the HTTP suite (inert for the core suites). */
struct cyclic_info {
	void (*func)(struct cyclic_info *);
	const char *name;
	unsigned long long delay_us;
	int registered;
};
void cyclic_register(struct cyclic_info *c, void (*func)(struct cyclic_info *),
		     unsigned long long delay_us, const char *name);
void cyclic_unregister(struct cyclic_info *c);
unsigned long get_timer(unsigned long base);
int mtd_is_partition(const struct mtd_info *mtd);
void mtd_probe_devices(void);
extern struct mtd_info *mock_devices[];
#define mtd_for_each_device(p) for ((p) = mock_devices[0]; (p); (p) = NULL)

#endif
