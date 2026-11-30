#ifndef PHYSICAL_WINDOW_H
#define PHYSICAL_WINDOW_H
#include <stddef.h>
#ifdef __UBOOT__
#include <linux/types.h>
#else
#include <stdint.h>
#endif
#define PW_BOOT_END ((uint64_t)2097152)
#define PW_MAX_PAYLOAD ((size_t)1048576)
/* Offline experimental ABI 2; no transport and no stock compatibility claim.
 * ABI 2 adds pw_geometry.boot_scope and pw_preflight_range(). The single
 * permitted exception to PW_MAX_PAYLOAD is the boot window: one full
 * [0, PW_BOOT_END) transaction with max_payload == PW_BOOT_END and
 * boot_scope set. Data windows keep max_payload <= PW_MAX_PAYLOAD; the cap
 * is never raised generally. */
enum pw_state { PW_READY, PW_PREFLIGHT, PW_REJECTED, PW_UNCERTAIN, PW_VERIFIED };
enum pw_result { PW_OK, PW_INVALID, PW_STATE, PW_MEMORY, PW_HASH, PW_BAD_BLOCK, PW_IO, PW_MISMATCH };
struct pw_geometry { uint64_t size, allowed_start, allowed_end; size_t page, erase, max_payload; int boot_scope; };
/* All callbacks synchronous, exact physical main-area addresses, no remapping,
 * skipping, retries or retained pointers. Return 0 only on success. is_bad:
 * 0=good, positive=bad, negative=inspection failure. Corrected reads require
 * an explicitly reviewed adapter policy; this core treats nonzero as failure.
 * Caller serializes access and holds an exclusive device/upload lease. */
struct pw_ops {
    void *ctx;
    int (*is_bad)(void *, uint64_t);
    int (*erase)(void *, uint64_t, size_t);
    int (*write)(void *, uint64_t, const void *, size_t, size_t *);
    int (*read)(void *, uint64_t, void *, size_t, size_t *);
    int (*sha256)(void *, const void *, size_t, unsigned char[32]);
};
/* Initialize ONCE per externally bound transaction; never reset after failure.
 * This object is not a persistent session or replay protection across reboot. */
struct pw_transaction {
    enum pw_state state;
    uint64_t offset;
    size_t length;
    unsigned char upload_sha256[32], readback_sha256[32];
};
int pw_execute(struct pw_transaction *, const struct pw_geometry *,
               const struct pw_ops *, uint64_t, const void *, size_t,
               const unsigned char expected_sha256[32]);
/* Read-only whole-range bad-block preflight. Sweeps [start,end) per
 * eraseblock through o->is_bad with no erase and no write. This is the
 * session-level obligation and MUST pass for the full session range
 * (including the boot range) before the session's first erase; it does not
 * replace the per-window preflight inside pw_execute, which stays. */
int pw_preflight_range(const struct pw_ops *o, const struct pw_geometry *g,
                       uint64_t start, uint64_t end);
#endif
