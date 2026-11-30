/* SPDX-License-Identifier: GPL-2.0+ */
#ifdef XR_HOST_TEST
#include "mock_uboot.h"
#else
#include <linux/mtd/mtd.h>
#include <linux/err.h>
#include <linux/string.h>
#include <malloc.h>
#include <u-boot/sha256.h>
#include <u-boot/schedule.h>
#endif
#include "xr_restore_adapter.h"
static struct {
    struct xr_status status;
    struct mtd_info *mtd;
    struct pw_geometry geometry;
    unsigned char *snapshot, digest[32];
    int (*event)(void *);
    void *event_ctx;
    int running;
    char target[128];
} owner;
static int bad(void *ctx, uint64_t at); /* forward: shared by the sweep */
static void release(void); /* forward: shared by the host reset */

int xr_restore_reserved(void) { return owner.status.busy || owner.status.consumed || owner.status.session_open; }
#ifdef XR_HOST_TEST
/* Test-only: emulate a reboot so suites can exercise fresh boot-lifetime
 * sessions. Never compiled into the recovery image. */
void xr_restore_host_reset(void)
{
    release();
    memset(&owner, 0, sizeof(owner));
}
#endif
int xr_restore_upload_allowed(unsigned long long session)
{
    return owner.status.session_open && session == owner.status.session &&
        !owner.status.boot_done && !owner.status.busy && !owner.running &&
        (!owner.status.consumed || owner.status.transaction.state == PW_VERIFIED) &&
        owner.status.next_offset < owner.status.scope_end;
}
int xr_restore_open(const char *target, unsigned long long session, uint64_t start, uint64_t end)
{
#if !defined(XR_HOST_TEST) && !defined(CONFIG_XR_RESTORE_OFFLINE_EXPERIMENT)
    (void)target; (void)session; (void)start; (void)end;
    return PW_STATE;
#endif
    struct mtd_info *m;
    const struct pw_ops sweep = {NULL, bad, NULL, NULL, NULL, NULL};
    int rc;
    if (xr_restore_reserved() || !target || !*target || strlen(target) >= sizeof(owner.target) ||
        !session || start < PW_BOOT_END || end <= start) return PW_STATE;
    m = get_mtd_device_nm(target);
    if (IS_ERR(m)) return PW_STATE;
    if (m->parent || m->offset || !mtd_type_is_nand(m) || !mtd_can_have_bb(m) ||
        !(m->flags & MTD_WRITEABLE) || m->numeraseregions || !m->size ||
        m->size > (((uint64_t)1 << 63) - 1) || !m->writesize || !m->erasesize ||
        m->erasesize % m->writesize || m->size % m->erasesize ||
        PW_BOOT_END % m->erasesize || PW_MAX_PAYLOAD % m->erasesize) {
        put_mtd_device(m);
        return PW_STATE;
    }
    /* Whole-session read-only sweep over [0, end), boot range included: the
     * first erase of this session can only happen after this passes, because
     * no window can be staged until session_open is granted here. */
    owner.mtd = m;
    owner.geometry = (struct pw_geometry){m->size, PW_BOOT_END, m->size,
        m->writesize, m->erasesize, PW_MAX_PAYLOAD, 0};
    owner.status.result = 0;
    rc = pw_preflight_range(&sweep, &owner.geometry, 0, end);
    put_mtd_device(m);
    owner.mtd = NULL;
    if (rc) {
        memset(&owner.geometry, 0, sizeof(owner.geometry));
        owner.status.result = rc;
        return rc; /* PW_BAD_BLOCK / PW_IO from the sweep, PW_INVALID scope */
    }
    strcpy(owner.target, target);
    memset(&owner.status, 0, sizeof(owner.status));
    owner.status.session = session;
    owner.status.scope_start = start;
    owner.status.next_offset = start;
    owner.status.scope_end = end;
    owner.status.session_open = 1;
    owner.status.precheck = 1;
    owner.snapshot = NULL;
    owner.running = 0;
    return PW_OK;
}
void xr_restore_status(struct xr_status *out) { if (out) *out = owner.status; }
static int service(void)
{
    schedule();
    return owner.event ? owner.event(owner.event_ctx) : 0;
}
static int check_geometry(void)
{
    struct mtd_info *m = owner.mtd;
    return m && !m->parent && !m->offset && !m->numeraseregions &&
        m->size == owner.geometry.size && m->writesize == owner.geometry.page &&
        m->erasesize == owner.geometry.erase && (m->flags & MTD_WRITEABLE);
}
static int bad(void *ctx, uint64_t at)
{
    int rc; (void)ctx;
    if (service() || !check_geometry()) return -EIO;
    rc = mtd_block_isbad(owner.mtd, (loff_t)at);
    owner.status.mtd_status = rc;
    owner.status.fail_addr = at; /* last inspected address, for diagnosis */
    return rc;
}
static int erase(void *ctx, uint64_t at, size_t n)
{
    struct erase_info e = {0}; int rc; (void)ctx;
    if (service() || !check_geometry()) return -EIO;
    e.mtd = owner.mtd; e.addr = at; e.len = n;
    e.fail_addr = (uint64_t)MTD_FAIL_ADDR_UNKNOWN;
    /* SPI NAND nanddev_mtd_erase returns synchronously WITHOUT setting state.
     * Zero state is accepted only with success and unknown fail_addr. Raw NAND
     * sets DONE. Never poll/retry an asynchronous or failed erase. scrub=0. */
    rc = mtd_erase(owner.mtd, &e);
    owner.status.mtd_status = rc; owner.status.fail_addr = e.fail_addr;
    if (rc) return rc;
    return (e.state && e.state != MTD_ERASE_DONE) ||
        e.fail_addr != (uint64_t)MTD_FAIL_ADDR_UNKNOWN ? -EIO : 0;
}
static int write_page(void *ctx, uint64_t at, const void *p, size_t n, size_t *done)
{
    int rc; (void)ctx; *done = 0;
    if (service() || !check_geometry()) return -EIO;
    rc = mtd_write(owner.mtd, (loff_t)at, n, done, p);
    owner.status.mtd_status = rc; owner.status.retlen = *done;
    return rc;
}
static int read_page(void *ctx, uint64_t at, void *p, size_t n, size_t *done)
{
    int rc; (void)ctx; *done = 0;
    if (service() || !check_geometry()) return -EIO;
    rc = mtd_read(owner.mtd, (loff_t)at, n, done, p);
    owner.status.mtd_status = rc; owner.status.retlen = *done;
    return rc; /* Including -EUCLEAN; no corrected-read exception. */
}
static int hash(void *ctx, const void *p, size_t n, unsigned char out[32])
{
    (void)ctx;
    if (service()) return -EIO;
    sha256_csum_wd(p, (unsigned)n, out, CHUNKSZ_SHA256);
    return 0;
}
static void release(void)
{
    free(owner.snapshot); owner.snapshot = NULL;
    if (owner.mtd) put_mtd_device(owner.mtd);
    owner.mtd = NULL;
    owner.status.busy = 0;
}
static int device_matches_session(struct mtd_info *m)
{
    /* Revalidated for every window: same whole raw device, no partitions,
     * no erase-region layout, geometry stable across the whole session. */
    if (m->parent || m->offset || !mtd_type_is_nand(m) || !mtd_can_have_bb(m) ||
        !(m->flags & MTD_WRITEABLE) || m->numeraseregions || !m->size ||
        m->size > (((uint64_t)1 << 63) - 1) || !m->writesize || !m->erasesize ||
        m->erasesize % m->writesize || m->size % m->erasesize ||
        PW_BOOT_END % m->erasesize || PW_MAX_PAYLOAD % m->erasesize)
        return 0;
    if (owner.status.verified_windows &&
        (m->size != owner.geometry.size || m->writesize != owner.geometry.page ||
         m->erasesize != owner.geometry.erase))
        return 0;
    return 1;
}
int xr_restore_begin(const char *name, unsigned long long session, unsigned id,
                     uint64_t off, const void *data, size_t n,
                     const unsigned char digest[32], int (*event)(void *), void *ctx)
{
    struct mtd_info *m;
#if !defined(XR_HOST_TEST) && !defined(CONFIG_XR_RESTORE_OFFLINE_EXPERIMENT)
    /* No production opt-in: mapping/BMT and recovery session are unproven. */
    (void)name; (void)session; (void)id; (void)off; (void)data; (void)n;
    (void)digest; (void)event; (void)ctx;
    return PW_STATE;
#endif
    /* A window can only exist inside an opened session, i.e. after the
     * whole-session sweep; there is deliberately no session-less staging. */
    if (!owner.status.session_open || owner.status.boot_done) return PW_STATE;
    if (!xr_restore_upload_allowed(session) || !name || strcmp(name, owner.target) ||
        off != owner.status.next_offset || !id || id <= owner.status.upload_id ||
        n > owner.status.scope_end - off) return PW_STATE;
    memset(&owner.status.transaction, 0, sizeof(owner.status.transaction));
    owner.status.consumed = 1; owner.status.busy = 1;
    owner.status.session = session; owner.status.upload_id = id;
    owner.status.transaction.offset = off; owner.status.transaction.length = n;
    owner.status.result = PW_INVALID;
    if (!*name || !data || !digest || !n ||
        n > PW_MAX_PAYLOAD || off < PW_BOOT_END) goto reject;
    m = get_mtd_device_nm(name);
    if (IS_ERR(m)) goto reject;
    owner.mtd = m;
    if (!device_matches_session(m)) goto reject;
    if (off % m->erasesize || n % m->erasesize || off >= m->size ||
        n > m->size - off) goto reject;
    if (owner.status.scope_end > m->size ||
        owner.status.scope_end % m->erasesize) goto reject;
    owner.geometry = (struct pw_geometry){m->size, PW_BOOT_END, m->size,
        m->writesize, m->erasesize, PW_MAX_PAYLOAD, 0};
    owner.snapshot = malloc(n);
    if (!owner.snapshot) { owner.status.result = PW_MEMORY; goto reject; }
    memcpy(owner.snapshot, data, n); memcpy(owner.digest, digest, 32);
    memcpy(owner.status.upload_digest, digest, 32);
    owner.event = event; owner.event_ctx = ctx;
    return PW_OK;
reject:
    owner.status.transaction.state = PW_REJECTED;
    release(); return owner.status.result;
}
int xr_restore_boot_begin(const char *name, unsigned long long session, unsigned id,
                          const void *data, size_t n, const unsigned char digest[32],
                          int (*event)(void *), void *ctx)
{
    struct mtd_info *m;
#if !defined(XR_HOST_TEST) && !defined(CONFIG_XR_RESTORE_OFFLINE_EXPERIMENT)
    /* No production opt-in: the boot window is not deployable. */
    (void)name; (void)session; (void)id; (void)data; (void)n;
    (void)digest; (void)event; (void)ctx;
    return PW_STATE;
#endif
    if (!owner.status.session_open || owner.status.boot_done ||
        owner.status.boot_window) return PW_STATE;
    if (session != owner.status.session || owner.status.busy || owner.running)
        return PW_STATE;
    if (owner.status.consumed && owner.status.transaction.state != PW_VERIFIED)
        return PW_STATE; /* a failed window already ended this session */
    /* Complete verified coverage of the whole data scope is the gate: the
     * session must span [PW_BOOT_END, device size) with every window done.
     * Writing only part of the non-boot region never satisfies this. */
    if (owner.status.scope_start != PW_BOOT_END) return PW_STATE;
    if (owner.status.next_offset != owner.status.scope_end) return PW_STATE;
    /* One full window only: split or partial boot requests are refused
     * before staging, so a malformed request does not consume the session. */
    if (!name || strcmp(name, owner.target) || !id || id <= owner.status.upload_id ||
        n != PW_BOOT_END || !data || !digest) return PW_STATE;
    /* Staged from here down: like xr_restore_begin, a failed staging or
     * execution ends the session; it is never retried or re-offered. */
    memset(&owner.status.transaction, 0, sizeof(owner.status.transaction));
    owner.status.consumed = 1; owner.status.busy = 1;
    owner.status.upload_id = id;
    owner.status.transaction.offset = 0;
    owner.status.transaction.length = n;
    owner.status.result = PW_INVALID;
    owner.status.boot_window = 1;
    m = get_mtd_device_nm(name);
    if (IS_ERR(m)) goto reject;
    owner.mtd = m;
    if (!device_matches_session(m) || m->size != owner.status.scope_end)
        goto reject; /* boot needs a full-device session */
    owner.geometry = (struct pw_geometry){m->size, 0, PW_BOOT_END,
        m->writesize, m->erasesize, PW_BOOT_END, 1};
    owner.snapshot = malloc(n);
    if (!owner.snapshot) { owner.status.result = PW_MEMORY; goto reject; }
    memcpy(owner.snapshot, data, n); memcpy(owner.digest, digest, 32);
    memcpy(owner.status.upload_digest, digest, 32);
    owner.event = event; owner.event_ctx = ctx;
    return PW_OK;
reject:
    owner.status.transaction.state = PW_REJECTED;
    owner.status.boot_window = 0;
    release();
    return owner.status.result;
}
int xr_restore_run(unsigned replies)
{
    const struct pw_ops ops = {NULL, bad, erase, write_page, read_page, hash};
    int rc, boot;
    if (owner.running || !owner.status.busy) return PW_STATE;
    if (replies) return PW_STATE; /* deferred, snapshot remains leased */
    owner.running = 1;
    boot = owner.status.boot_window;
    rc = pw_execute(&owner.status.transaction, &owner.geometry, &ops,
        owner.status.transaction.offset, owner.snapshot,
        owner.status.transaction.length, owner.digest);
    owner.status.result = rc;
    if (rc == PW_OK && owner.status.session_open) {
        if (boot) owner.status.boot_done = 1; /* terminal, no replay */
        else {
            owner.status.next_offset += owner.status.transaction.length;
            owner.status.verified_windows++;
        }
    }
    owner.status.boot_window = 0;
    release(); owner.running = 0;
    return rc;
}
