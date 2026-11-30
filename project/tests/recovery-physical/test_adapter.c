/* SPDX-License-Identifier: GPL-2.0+ */
/* Adapter session host tests: full-recovery ordering (data coverage before
 * the single boot window), whole-session preflight before any erase, boot
 * split/early rejection, boot re-check, terminal state, failure no-retry
 * and boundary refusal at real 512 MiB geometry plus focused 4 MiB cases. */
#include "mock_uboot.h"
#include "xr_restore_adapter.h"

static int failures, checks;
#define CHECK(cond, name) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL %s (line %d)\n", name, __LINE__); } \
} while (0)

#define SESS 0x12345678ULL
#define WIN  ((size_t)1024 * 1024)
#define PAGE 2048u
#define ERASEB ((uint64_t)128 * 1024)
#define DEV4M  ((uint64_t)4 * 1024 * 1024)
#define DEV512M ((uint64_t)512 * 1024 * 1024)

static unsigned char *win, *bootimg, dg[32];

static void digest_fill(void *p, size_t n, unsigned char byte)
{
    memset(p, byte, n);
    sha256_csum_wd(p, (unsigned)n, dg, CHUNKSZ_SHA256);
}

static void t1_full_session_512m(void)
{
    struct xr_status st;
    uint64_t off;
    unsigned id = 0, i;
    int b;

    xr_restore_host_reset();
    mock_init(DEV512M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV512M) == PW_OK,
          "T1 open full 512MiB session");
    xr_restore_status(&st);
    CHECK(st.precheck == 1 && st.session_open == 1 &&
          st.scope_start == PW_BOOT_END && st.scope_end == DEV512M,
          "T1 open status fields");
    CHECK(mock.isbad_calls == DEV512M / ERASEB,
          "T1 whole-session sweep covered every block");
    CHECK(mock.erase_calls == 0, "T1 no erase before or during sweep");

    CHECK(xr_restore_boot_begin("nand0", SESS, 1, bootimg, PW_BOOT_END, dg,
                                NULL, NULL) == PW_STATE,
          "T1 boot rejected before any coverage");

    for (off = PW_BOOT_END, id = 0; off < DEV512M; off += WIN) {
        digest_fill(win, WIN, (unsigned char)((off >> 20) & 0xff));
        id++;
        if (xr_restore_upload_allowed(SESS) != 1) {
            CHECK(0, "T1 upload allowed mid-session");
            break;
        }
        if (xr_restore_begin("nand0", SESS, id, off, win, WIN, dg,
                             NULL, NULL) != PW_OK) {
            CHECK(0, "T1 begin window");
            break;
        }
        if (xr_restore_run(0) != PW_OK) {
            CHECK(0, "T1 run window");
            break;
        }
        if (off == PW_BOOT_END + 5 * WIN) {
            CHECK(xr_restore_boot_begin("nand0", SESS, id + 1, bootimg,
                                        PW_BOOT_END, dg, NULL, NULL) == PW_STATE,
                  "T1 boot rejected mid-coverage");
        }
    }
    xr_restore_status(&st);
    CHECK(st.next_offset == DEV512M && st.verified_windows ==
          (unsigned)((DEV512M - PW_BOOT_END) / WIN),
          "T1 complete contiguous coverage");
    CHECK(xr_restore_boot_begin("nand0", SESS, id + 1, win, WIN, dg,
                                NULL, NULL) == PW_STATE,
          "T1 split boot (1MiB) rejected");
    CHECK(xr_restore_boot_begin("nand0", SESS, id + 1, bootimg,
                                PW_BOOT_END - ERASEB, dg, NULL, NULL) == PW_STATE,
          "T1 split boot (2MiB-128K) rejected");
    CHECK(xr_restore_boot_begin("nand0", SESS, id + 1, bootimg,
                                PW_BOOT_END + ERASEB, dg, NULL, NULL) == PW_STATE,
          "T1 oversize boot rejected");
    CHECK(xr_restore_boot_begin("nand0", SESS + 1, id + 1, bootimg,
                                PW_BOOT_END, dg, NULL, NULL) == PW_STATE,
          "T1 boot wrong session rejected");
    CHECK(xr_restore_boot_begin("nand0", SESS, id, bootimg,
                                PW_BOOT_END, dg, NULL, NULL) == PW_STATE,
          "T1 boot stale id rejected");
    CHECK(xr_restore_boot_begin("other", SESS, id + 1, bootimg,
                                PW_BOOT_END, dg, NULL, NULL) == PW_STATE,
          "T1 boot wrong target rejected");
    xr_restore_status(&st);
    CHECK(st.boot_window == 0 && st.busy == 0,
          "T1 malformed boot requests are non-destructive");

    digest_fill(bootimg, (size_t)PW_BOOT_END, 0xa5);
    CHECK(xr_restore_boot_begin("nand0", SESS, id + 1, bootimg,
                                (size_t)PW_BOOT_END, dg, NULL, NULL) == PW_OK,
          "T1 full boot window staged after coverage");
    CHECK(xr_restore_run(0) == PW_OK, "T1 boot window verified");

    xr_restore_status(&st);
    CHECK(st.boot_done == 1 && st.boot_window == 0,
          "T1 terminal boot state");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T1 no uploads after boot");
    CHECK(xr_restore_begin("nand0", SESS, id + 2, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE,
          "T1 no new windows after boot");
    CHECK(xr_restore_boot_begin("nand0", SESS, id + 2, bootimg,
                                (size_t)PW_BOOT_END, dg, NULL, NULL) == PW_STATE,
          "T1 no boot replay");
    CHECK(xr_restore_open("nand0", SESS + 1, PW_BOOT_END, DEV512M) == PW_STATE,
          "T1 no new session after boot");
    CHECK(xr_restore_reserved() == 1, "T1 reservation held to reboot");

    CHECK(mock.isbad_calls == DEV512M / ERASEB +
          ((DEV512M - PW_BOOT_END) / ERASEB) + PW_BOOT_END / ERASEB,
          "T1 exact isbad count (sweep + per-window + boot recheck)");
    CHECK(mock.erase_calls == DEV512M / ERASEB, "T1 every block erased once");
    CHECK(mock.write_calls == DEV512M / PAGE && mock.read_calls == DEV512M / PAGE,
          "T1 exact page write/read counts");
    for (b = 0; b < 16; b++)
        if (!mock_block_is_uniform(b, 0xa5)) { CHECK(0, "T1 boot bytes"); break; }
    for (b = 16, i = 0; b < (int)(DEV512M / ERASEB); b++, i++) {
        unsigned char want = (unsigned char)(((uint64_t)b * ERASEB >> 20) & 0xff);
        if (!mock_block_is_uniform(b, want)) { CHECK(0, "T1 window bytes"); break; }
    }
    if (b == (int)(DEV512M / ERASEB)) CHECK(1, "T1 window bytes");
    CHECK(mock.violations == 0, "T1 no protocol violations");
}

static void t2_open_preflight(void)
{
    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    mock_mark_bad(DEV4M - ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_BAD_BLOCK,
          "T2 tail-region bad block rejected at open");
    CHECK(mock.erase_calls == 0 && mock.write_calls == 0,
          "T2 rejection before first erase");
    CHECK(xr_restore_reserved() == 0, "T2 failed open leaves no session");

    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    mock_mark_bad(3 * ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_BAD_BLOCK,
          "T2 boot-range bad block rejected at open");
    CHECK(mock.isbad_calls == 4, "T2 sweep stops at first bad block");

    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    mock_mark_bad(PW_BOOT_END);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_BAD_BLOCK,
          "T2 first data block bad rejected at open");

    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M + 1) == PW_INVALID,
          "T2 scope beyond device rejected");
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M - ERASEB / 2) ==
          PW_INVALID, "T2 unaligned scope rejected");
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END - ERASEB, DEV4M) == PW_STATE,
          "T2 scope inside boot range rejected");
    CHECK(xr_restore_open("nand0", SESS, DEV4M, DEV4M) == PW_STATE,
          "T2 empty scope rejected");
    CHECK(xr_restore_open("missing", SESS, PW_BOOT_END, DEV4M) == PW_STATE,
          "T2 unknown device rejected");
    CHECK(xr_restore_open("nand0", 0, PW_BOOT_END, DEV4M) == PW_STATE,
          "T2 zero session id rejected");
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, 3 * 1024 * 1024) == PW_OK,
          "T2 partial-scope data session allowed");
}

static void t3_boot_recheck(void)
{
    struct xr_status st;
    unsigned long erases;

    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T3 open");
    digest_fill(win, WIN, 0x11);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_OK &&
          xr_restore_run(0) == PW_OK, "T3 window 1");
    digest_fill(win, WIN, 0x22);
    CHECK(xr_restore_begin("nand0", SESS, 2, 3 * 1024 * 1024, win, WIN, dg,
                           NULL, NULL) == PW_OK &&
          xr_restore_run(0) == PW_OK, "T3 window 2");
    mock_mark_bad(2 * ERASEB); /* boot block turns bad AFTER the sweep */
    digest_fill(bootimg, (size_t)PW_BOOT_END, 0xa5);
    CHECK(xr_restore_boot_begin("nand0", SESS, 3, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) == PW_OK,
          "T3 boot staged after coverage");
    erases = mock.erase_calls;
    CHECK(xr_restore_run(0) == PW_BAD_BLOCK,
          "T3 boot re-check catches new bad block");
    CHECK(mock.erase_calls == erases, "T3 boot bad block before boot erase");
    xr_restore_status(&st);
    CHECK(st.boot_done == 0, "T3 failed boot is not terminal");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T3 failed boot ends session");
    CHECK(xr_restore_boot_begin("nand0", SESS, 4, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) == PW_STATE,
          "T3 no boot retry");
    CHECK(mock.violations == 0, "T3 no protocol violations");
}

static void t4_no_retry(void)
{
    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T4 open");
    digest_fill(win, WIN, 0x33);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_OK &&
          xr_restore_run(0) == PW_OK, "T4 first window ok");
    digest_fill(win, WIN, 0x44);
    mock_fail_write_at((long)(WIN / PAGE) + 1); /* first page of window 2 */
    CHECK(xr_restore_begin("nand0", SESS, 2, 3 * 1024 * 1024, win, WIN, dg,
                           NULL, NULL) == PW_OK, "T4 second window staged");
    CHECK(xr_restore_run(0) != PW_OK, "T4 injected write failure reported");
    CHECK(mock.write_calls == WIN / PAGE + 1,
          "T4 exactly one attempt at the failing page, no retry");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T4 dead session after failure");
    CHECK(xr_restore_begin("nand0", SESS, 3, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE,
          "T4 no window after failure");
    CHECK(xr_restore_boot_begin("nand0", SESS, 3, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) == PW_STATE,
          "T4 no boot after failure");

    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK,
          "T4 open (erase fault case)");
    digest_fill(win, WIN, 0x55);
    mock_fail_erase_at(1);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_OK, "T4 window staged");
    CHECK(xr_restore_run(0) != PW_OK, "T4 injected erase failure reported");
    CHECK(mock.erase_calls == 1, "T4 single erase attempt, no retry");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T4 dead session (erase fault)");
}

static void t5_bounds(void)
{
    uint64_t off;

    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE,
          "T5 begin without opened session refused");
    CHECK(xr_restore_boot_begin("nand0", SESS, 1, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) == PW_STATE,
          "T5 boot without opened session refused");

    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T5 open");
    CHECK(xr_restore_begin("nand0", SESS + 9, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE, "T5 wrong session");
    CHECK(xr_restore_begin("nand0", SESS, 0, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE, "T5 zero id");
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END + 1, win, WIN, dg,
                           NULL, NULL) == PW_STATE, "T5 unaligned offset");
    CHECK(xr_restore_begin("nand0", SESS, 1, 3 * 1024 * 1024, win, WIN, dg,
                           NULL, NULL) == PW_STATE, "T5 non-contiguous offset");
    CHECK(xr_restore_begin("other", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_STATE, "T5 wrong target");
    CHECK(xr_restore_begin("nand0", SESS, 1, 3 * 1024 * 1024, win,
                           2 * 1024 * 1024, dg, NULL, NULL) == PW_STATE,
          "T5 window beyond scope end");
    CHECK(mock.erase_calls == 0 && mock.write_calls == 0,
          "T5 refusals touched nothing");

    /* Burning refusals (staging-level) each end the session: fresh cases. */
    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T5 open b1");
    digest_fill(win, WIN, 0x66);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN + 128 * 1024,
                           dg, NULL, NULL) != PW_OK,
          "T5 window above PW_MAX_PAYLOAD refused");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T5 oversize staging ended session");

    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T5 open b2");
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, 0, dg,
                           NULL, NULL) != PW_OK, "T5 zero length refused");
    CHECK(xr_restore_upload_allowed(SESS) == 0, "T5 zero-length staging ended session");

    /* Smaller lawful windows also work and still gate the boot. */
    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, DEV4M) == PW_OK, "T5 open b3");
    for (off = PW_BOOT_END; off < DEV4M; off += WIN / 2) {
        digest_fill(win, WIN / 2, (unsigned char)(0x80 + (off >> 20)));
        CHECK(xr_restore_begin("nand0", SESS, (unsigned)(off / (WIN / 2)) + 1, off,
                               win, WIN / 2, dg, NULL, NULL) == PW_OK,
              "T5 half-window begin");
        CHECK(xr_restore_run(0) == PW_OK, "T5 half-window run");
    }
    digest_fill(bootimg, (size_t)PW_BOOT_END, 0x77);
    CHECK(xr_restore_boot_begin("nand0", SESS, 99, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) == PW_OK &&
          xr_restore_run(0) == PW_OK,
          "T5 half-window session boots after full coverage");

    /* Partial data scope (not the whole device) never permits boot. */
    xr_restore_host_reset();
    mock_init(DEV4M, PAGE, (uint32_t)ERASEB);
    CHECK(xr_restore_open("nand0", SESS, PW_BOOT_END, 3 * 1024 * 1024) == PW_OK,
          "T5 partial scope open");
    digest_fill(win, WIN, 0x88);
    CHECK(xr_restore_begin("nand0", SESS, 1, PW_BOOT_END, win, WIN, dg,
                           NULL, NULL) == PW_OK &&
          xr_restore_run(0) == PW_OK, "T5 partial scope covered");
    digest_fill(bootimg, (size_t)PW_BOOT_END, 0x99);
    CHECK(xr_restore_boot_begin("nand0", SESS, 2, bootimg, (size_t)PW_BOOT_END,
                                dg, NULL, NULL) != PW_OK,
          "T5 boot refused on non-whole-device session");
    CHECK(xr_restore_upload_allowed(SESS) == 0,
          "T5 refused boot staging ended the partial session");
}

int main(void)
{
    win = malloc(WIN);
    bootimg = malloc(PW_BOOT_END);
    if (!win || !bootimg) return 2;

    t1_full_session_512m();
    t2_open_preflight();
    t3_boot_recheck();
    t4_no_retry();
    t5_bounds();

    printf("adapter: %d checks, %d failures\n", checks, failures);
    free(win);
    free(bootimg);
    mock_release();
    return failures ? 1 : 0;
}
