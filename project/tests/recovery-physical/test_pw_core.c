/* SPDX-License-Identifier: GPL-2.0+ */
/* Core (physical_window) host tests: scope matrix, preflight-before-erase,
 * the explicit 2 MiB boot exception and the no-general-raise rule. */
#include "mock_uboot.h"
#include "physical_window.h"

static int failures, checks;
#define CHECK(cond, name) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL %s (line %d)\n", name, __LINE__); } \
} while (0)

#define DEV4M ((uint64_t)4 * 1024 * 1024)
#define WIN   ((size_t)1024 * 1024)
#define PAGE  2048u
#define ERASE ((size_t)128 * 1024)

static int op_isbad(void *c, uint64_t a)
{ (void)c; return mtd_block_isbad(&mock.dev, (loff_t)a); }

static int op_erase(void *c, uint64_t a, size_t n)
{
    struct erase_info e = {0};
    int rc;
    (void)c;
    e.mtd = &mock.dev; e.addr = a; e.len = n;
    e.fail_addr = MTD_FAIL_ADDR_UNKNOWN;
    rc = mtd_erase(&mock.dev, &e);
    if (rc) return rc;
    return (e.state && e.state != MTD_ERASE_DONE) ||
           e.fail_addr != MTD_FAIL_ADDR_UNKNOWN ? -EIO : 0;
}

static int op_write(void *c, uint64_t a, const void *p, size_t n, size_t *d)
{ (void)c; return mtd_write(&mock.dev, (loff_t)a, n, d, p); }

static int op_read(void *c, uint64_t a, void *p, size_t n, size_t *d)
{ (void)c; return mtd_read(&mock.dev, (loff_t)a, n, d, p); }

static int op_sha(void *c, const void *p, size_t n, unsigned char out[32])
{ (void)c; sha256_csum_wd(p, (unsigned)n, out, CHUNKSZ_SHA256); return 0; }

static const struct pw_ops ops = { NULL, op_isbad, op_erase, op_write, op_read, op_sha };

static struct pw_geometry data_geometry(void)
{
    struct pw_geometry g = { DEV4M, PW_BOOT_END, DEV4M, PAGE, ERASE, PW_MAX_PAYLOAD, 0 };
    return g;
}

int main(void)
{
    struct pw_transaction t;
    struct pw_geometry g;
    unsigned char *buf = malloc(WIN), dg[32];
    unsigned char abc[3] = { 'a', 'b', 'c' };
    const char *want_abc =
        "\xba\x78\x16\xbf\x8f\x01\xcf\xea\x41\x41\x40\xde\x5d\xae\x22\x23"
        "\xb0\x03\x61\xa3\x96\x17\x7a\x9c\xb4\x10\xff\x61\xf2\x00\x15\xad";
    unsigned long before;

    /* SHA-256 self check so digest assertions are meaningful. */
    sha256_csum_wd(abc, 3, dg, CHUNKSZ_SHA256);
    CHECK(memcmp(dg, want_abc, 32) == 0, "sha256 known vector");

    /* pw_preflight_range: clean sweep. */
    mock_init(DEV4M, PAGE, ERASE);
    g = data_geometry();
    CHECK(pw_preflight_range(&ops, &g, 0, DEV4M) == PW_OK, "preflight clean");
    CHECK(mock.isbad_calls == DEV4M / ERASE, "preflight swept every block");
    CHECK(mock.erase_calls == 0 && mock.write_calls == 0,
          "preflight is read-only");

    /* pw_preflight_range: tail bad block rejected before any erase. */
    mock_init(DEV4M, PAGE, ERASE);
    mock_mark_bad(DEV4M - ERASE);
    g = data_geometry();
    CHECK(pw_preflight_range(&ops, &g, 0, DEV4M) == PW_BAD_BLOCK,
          "preflight rejects tail bad block");
    CHECK(mock.erase_calls == 0, "no erase during preflight rejection");

    /* pw_preflight_range: argument matrix. */
    CHECK(pw_preflight_range(&ops, &g, 1, DEV4M) == PW_INVALID, "unaligned start");
    CHECK(pw_preflight_range(&ops, &g, 0, DEV4M + 1) == PW_INVALID, "end past device");
    CHECK(pw_preflight_range(&ops, &g, DEV4M, DEV4M) == PW_INVALID, "empty range");
    CHECK(pw_preflight_range(&ops, &g, ERASE, 0) == PW_INVALID, "end below start");

    /* Data window happy path: fixed addresses, erase-before-write verified. */
    mock_init(DEV4M, PAGE, ERASE);
    memset(buf, 0x5a, WIN);
    sha256_csum_wd(buf, (unsigned)WIN, dg, CHUNKSZ_SHA256);
    g = data_geometry();
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, WIN, dg) == PW_OK,
          "data window verified");
    CHECK(t.state == PW_VERIFIED, "data window state");
    CHECK(mock_block_is_uniform(16, 0x5a) && mock_block_is_uniform(23, 0x5a),
          "data window bytes at fixed blocks");
    CHECK(mock.erase_calls == WIN / ERASE, "one erase per block");
    CHECK(mock.violations == 0, "no protocol violations");

    /* Per-window bad block: rejected before this window's first erase. */
    mock_init(DEV4M, PAGE, ERASE);
    mock_mark_bad(PW_BOOT_END + 5 * ERASE);
    memset(buf, 0xc3, WIN);
    sha256_csum_wd(buf, (unsigned)WIN, dg, CHUNKSZ_SHA256);
    g = data_geometry();
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, WIN, dg) == PW_BAD_BLOCK,
          "window bad block rejected");
    CHECK(mock.erase_calls == 0, "bad block caught before window erase");
    CHECK(t.state == PW_REJECTED, "rejected state");
    CHECK(mock.violations == 0, "bad block never touched");

    /* Wrong digest: refused before any inspection or erase. */
    mock_init(DEV4M, PAGE, ERASE);
    memset(buf, 1, WIN);
    memset(dg, 0, 32);
    g = data_geometry();
    memset(&t, 0, sizeof(t));
    before = mock.isbad_calls;
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, WIN, dg) == PW_HASH,
          "digest mismatch rejected");
    CHECK(mock.isbad_calls == before && mock.erase_calls == 0,
          "digest checked before preflight/erase");

    /* No general payload raise: 2 MiB max_payload with data scope invalid. */
    mock_init(DEV4M, PAGE, ERASE);
    g = data_geometry();
    g.max_payload = PW_BOOT_END;
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, PW_BOOT_END, dg) == PW_INVALID,
          "data scope refuses raised max_payload");
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, WIN + ERASE, dg) == PW_INVALID,
          "data window above PW_MAX_PAYLOAD");
    CHECK(mock.erase_calls == 0 && mock.write_calls == 0,
          "rejected windows touch nothing");

    /* Boot scope matrix: exactly one full [0, PW_BOOT_END) window. */
    mock_init(DEV4M, PAGE, ERASE);
    g = data_geometry();
    g.allowed_start = 0; g.allowed_end = PW_BOOT_END;
    g.max_payload = PW_BOOT_END; g.boot_scope = 1;
    memset(buf, 0xa5, WIN);
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, 0, buf, WIN, dg) == PW_INVALID,
          "boot scope refuses 1 MiB split");
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, ERASE, buf, PW_BOOT_END, dg) == PW_INVALID,
          "boot scope refuses nonzero offset");
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, 0, buf, PW_BOOT_END + ERASE, dg) == PW_INVALID,
          "boot scope refuses oversize");
    CHECK(mock.erase_calls == 0, "rejected boot shapes erase nothing");
    {
        unsigned char *big = malloc(PW_BOOT_END);
        memset(big, 0x3c, PW_BOOT_END);
        sha256_csum_wd(big, (unsigned)PW_BOOT_END, dg, CHUNKSZ_SHA256);
        memset(&t, 0, sizeof(t));
        CHECK(pw_execute(&t, &g, &ops, 0, big, PW_BOOT_END, dg) == PW_OK,
              "boot window verified");
        CHECK(mock_block_is_uniform(0, 0x3c) && mock_block_is_uniform(15, 0x3c),
              "boot bytes at fixed blocks 0..15");
        CHECK(mock.erase_calls == PW_BOOT_END / ERASE, "boot erase count");
        free(big);
    }

    /* Data scope cannot use the boot geometry and vice versa. */
    g = data_geometry();
    memset(&t, 0, sizeof(t));
    CHECK(pw_execute(&t, &g, &ops, 0, buf, PW_BOOT_END, dg) == PW_INVALID,
          "data scope refuses boot range");
    CHECK(mock.violations == 0, "still no protocol violations");

    /* Transaction reuse without reset is refused. */
    memset(&t, 0, sizeof(t));
    t.state = PW_VERIFIED;
    CHECK(pw_execute(&t, &g, &ops, PW_BOOT_END, buf, WIN, dg) == PW_STATE,
          "non-READY transaction refused");

    printf("pw_core: %d checks, %d failures\n", checks, failures);
    free(buf);
    mock_release();
    return failures ? 1 : 0;
}
