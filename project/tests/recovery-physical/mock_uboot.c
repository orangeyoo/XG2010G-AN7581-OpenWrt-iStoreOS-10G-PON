/* SPDX-License-Identifier: GPL-2.0+ */
/* Host mock implementation for the recovery-physical test suites. */
#include "mock_uboot.h"

struct mock_nand_state mock;
static const char *MOCK_NAME = "nand0";

void mock_note(const char *what)
{
    if (mock.note_n < 8)
        snprintf(mock.notes[mock.note_n], sizeof(mock.notes[0]), "%s", what);
    mock.note_n++;
    mock.violations++;
}

static void mock_free_data(void)
{
    int i;

    for (i = 0; i < MOCK_MAX_BLOCKS; i++) {
        free(mock.data[i]);
        mock.data[i] = NULL;
    }
}

void mock_release(void)
{
    mock_free_data();
}

void mock_init(uint64_t size, uint32_t page, uint32_t erase)
{
    mock_free_data();
    memset(&mock, 0, sizeof(mock));
    mock.dev.name = MOCK_NAME;
    mock.dev.size = size;
    mock.dev.writesize = page;
    mock.dev.erasesize = erase;
    mock.dev.type = MTD_NANDFLASH;
    mock.dev.flags = MTD_WRITEABLE;
    mock.layout_ok = page && erase % page == 0 &&
        erase / page <= MOCK_MAX_PAGES_PER_BLOCK &&
        size % erase == 0 && size / erase <= MOCK_MAX_BLOCKS;
    if (!mock.layout_ok)
        mock_note("geometry does not fit the mock model");
}

static int mock_pages_per_block(void)
{
    return (int)(mock.dev.erasesize / mock.dev.writesize);
}

static int mock_page_index(uint64_t addr)
{
    int b = (int)(addr / mock.dev.erasesize);
    int p = (int)((addr % mock.dev.erasesize) / mock.dev.writesize);
    return b * MOCK_MAX_PAGES_PER_BLOCK + p;
}

static int mock_page_get(int idx)
{
    return (mock.page_written[idx >> 3] >> (idx & 7)) & 1;
}

static void mock_page_set(int idx, int v)
{
    if (v)
        mock.page_written[idx >> 3] |= (unsigned char)(1 << (idx & 7));
    else
        mock.page_written[idx >> 3] &= (unsigned char)~(1 << (idx & 7));
}

int mock_block_of(uint64_t addr)
{
    if (addr >= mock.dev.size) {
        mock_note("address outside device");
        return -1;
    }
    return (int)(addr / mock.dev.erasesize);
}

void mock_mark_bad(uint64_t addr)
{
    int b = mock_block_of(addr);
    if (b >= 0) mock.bad[b] = 1;
}

void mock_clear_bad(uint64_t addr)
{
    int b = mock_block_of(addr);
    if (b >= 0) mock.bad[b] = 0;
}

const unsigned char *mock_block_data(int block)
{
    int i, base;

    if (!mock.layout_ok || block < 0 || block >= MOCK_MAX_BLOCKS)
        return NULL;
    if (!mock.data[block])
        return NULL;
    base = block * MOCK_MAX_PAGES_PER_BLOCK;
    for (i = 0; i < mock_pages_per_block(); i++)
        if (!mock_page_get(base + i))
            return NULL; /* not fully written */
    return mock.data[block];
}

int mock_block_is_uniform(int block, unsigned char byte)
{
    const unsigned char *p = mock_block_data(block);
    uint32_t i;

    if (!p) return 0;
    for (i = 0; i < mock.dev.erasesize; i++)
        if (p[i] != byte) return 0;
    return 1;
}

void mock_fail_write_at(long nth) { mock.fail_write_at = nth; }
void mock_fail_erase_at(long nth) { mock.fail_erase_at = nth; }

static int mtd_ok(const struct mtd_info *mtd)
{
    return mtd == &mock.dev && mock.layout_ok;
}

struct mtd_info *get_mtd_device_nm(const char *name)
{
    if (name && !strcmp(name, mock.dev.name))
        return &mock.dev;
    return ERR_PTR(-ENODEV);
}

void put_mtd_device(struct mtd_info *mtd) { (void)mtd; }

int mtd_block_isbad(struct mtd_info *mtd, loff_t ofs)
{
    int b;

    if (!mtd_ok(mtd) || ofs < 0 || (uint64_t)ofs >= mtd->size ||
        (uint64_t)ofs % mtd->erasesize) {
        mock_note("isbad out of bounds or unaligned");
        return -EINVAL;
    }
    mock.isbad_calls++;
    b = (int)((uint64_t)ofs / mtd->erasesize);
    return mock.bad[b];
}

int mtd_erase(struct mtd_info *mtd, struct erase_info *e)
{
    uint64_t addr, end;

    mock.erase_calls++;
    if (!mtd_ok(mtd) || !e || !e->len || e->addr % mtd->erasesize ||
        e->len % mtd->erasesize || e->addr + e->len > mtd->size) {
        mock_note("erase out of bounds or unaligned");
        return -EINVAL;
    }
    if (mock.fail_erase_at && (long)mock.erase_calls == mock.fail_erase_at) {
        e->state = 0;
        e->fail_addr = e->addr;
        return -EIO;
    }
    for (addr = e->addr, end = e->addr + e->len; addr < end;
         addr += mtd->erasesize) {
        int b = (int)(addr / mtd->erasesize);
        int i, base = b * MOCK_MAX_PAGES_PER_BLOCK;
        if (mock.bad[b]) {
            mock_note("erase of factory-bad block attempted");
            return -EIO;
        }
        mock.erase_per_block[b]++;
        for (i = 0; i < mock_pages_per_block(); i++)
            mock_page_set(base + i, 0);
    }
    e->state = MTD_ERASE_DONE;
    e->fail_addr = MTD_FAIL_ADDR_UNKNOWN;
    return 0;
}

int mtd_write(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen,
              const void *buf)
{
    uint64_t off;
    int b;

    mock.write_calls++;
    if (retlen) *retlen = 0;
    if (!mtd_ok(mtd) || !buf || !len || (uint64_t)to % mtd->writesize ||
        len % mtd->writesize || (uint64_t)to + len > mtd->size) {
        mock_note("write out of bounds or unaligned");
        return -EINVAL;
    }
    b = (int)((uint64_t)to / mtd->erasesize);
    if (((uint64_t)to + len - 1) / mtd->erasesize != (uint64_t)b) {
        mock_note("write straddles eraseblocks");
        return -EINVAL;
    }
    if (mock.bad[b]) {
        mock_note("write to factory-bad block attempted");
        return -EIO;
    }
    for (off = (uint64_t)to; off < (uint64_t)to + len; off += mtd->writesize)
        if (mock_page_get(mock_page_index(off))) {
            mock_note("page rewritten without erase");
            return -EIO;
        }
    if (mock.fail_write_at && (long)mock.write_calls == mock.fail_write_at)
        return -EIO;
    if (!mock.data[b]) {
        mock.data[b] = malloc(mtd->erasesize);
        if (!mock.data[b]) return -ENOMEM;
    }
    memcpy(mock.data[b] + ((uint64_t)to % mtd->erasesize), buf, len);
    for (off = (uint64_t)to; off < (uint64_t)to + len; off += mtd->writesize)
        mock_page_set(mock_page_index(off), 1);
    if (retlen) *retlen = len;
    return 0;
}

int mtd_read(struct mtd_info *mtd, loff_t from, size_t len, size_t *retlen,
             void *buf)
{
    uint64_t off;

    mock.read_calls++;
    if (retlen) *retlen = 0;
    if (!mtd_ok(mtd) || !buf || !len || (uint64_t)from % mtd->writesize ||
        len % mtd->writesize || (uint64_t)from + len > mtd->size) {
        mock_note("read out of bounds or unaligned");
        return -EINVAL;
    }
    if (mock.bad[(int)((uint64_t)from / mtd->erasesize)]) {
        mock_note("read of factory-bad block attempted");
        return -EIO;
    }
    for (off = (uint64_t)from; off < (uint64_t)from + len;
         off += mtd->writesize) {
        int b = (int)(off / mtd->erasesize);
        void *dst = (char *)buf + (off - (uint64_t)from);
        if (!mock_page_get(mock_page_index(off)) || !mock.data[b])
            memset(dst, 0xff, mtd->writesize);
        else
            memcpy(dst, mock.data[b] + (off % mtd->erasesize),
                   mtd->writesize);
    }
    if (retlen) *retlen = len;
    return 0;
}

static struct cyclic_info *mock_cyclics[4];

void schedule(void)
{
	int i;

	for (i = 0; i < 4; i++)
		if (mock_cyclics[i] && mock_cyclics[i]->registered &&
		    mock_cyclics[i]->func)
			mock_cyclics[i]->func(mock_cyclics[i]);
}

void cyclic_register(struct cyclic_info *c, void (*func)(struct cyclic_info *),
		     unsigned long long delay_us, const char *name)
{
	int i;

	c->func = func;
	c->name = name;
	c->delay_us = delay_us;
	c->registered = 1;
	for (i = 0; i < 4; i++)
		if (!mock_cyclics[i]) {
			mock_cyclics[i] = c;
			return;
		}
}

void cyclic_unregister(struct cyclic_info *c)
{
	int i;

	c->registered = 0;
	for (i = 0; i < 4; i++)
		if (mock_cyclics[i] == c)
			mock_cyclics[i] = NULL;
}

static unsigned long mock_ms;

unsigned long get_timer(unsigned long base)
{
	mock_ms += 1;
	return mock_ms - base;
}

int mtd_is_partition(const struct mtd_info *mtd)
{
	return mtd && mtd->parent != NULL;
}

void mtd_probe_devices(void) { }

struct mtd_info *mock_devices[] = { &mock.dev, NULL };

static uint32_t ror32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_block(const unsigned char *blk, uint32_t h[8])
{
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,
        0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
        0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,
        0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,
        0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
        0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,
        0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,
        0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
        0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t w[64], a, b, c, d, e, f, g, hh, t1, t2;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3];
    e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);

        t1 = hh + S1 + ch + K[i] + w[i];
        t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256_csum_wd(const unsigned char *input, unsigned int ilen,
                    unsigned char *output, unsigned int chunksz)
{
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    unsigned char tail[128];
    uint64_t bits = (uint64_t)ilen * 8;
    unsigned int rem = ilen % 64, padlen, i;

    (void)chunksz;
    for (i = 0; i + 64 <= ilen; i += 64)
        sha256_block(input + i, h);
    memset(tail, 0, sizeof(tail));
    memcpy(tail, input + ilen - rem, rem);
    tail[rem] = 0x80;
    padlen = (rem >= 56) ? 128 : 64;
    for (i = 0; i < 8; i++)
        tail[padlen - 1 - i] = (unsigned char)(bits >> (8 * i));
    sha256_block(tail, h);
    if (padlen == 128)
        sha256_block(tail + 64, h);
    for (i = 0; i < 8; i++) {
        output[i * 4] = (unsigned char)(h[i] >> 24);
        output[i * 4 + 1] = (unsigned char)(h[i] >> 16);
        output[i * 4 + 2] = (unsigned char)(h[i] >> 8);
        output[i * 4 + 3] = (unsigned char)h[i];
    }
}
