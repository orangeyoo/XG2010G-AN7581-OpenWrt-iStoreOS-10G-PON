/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef XR_RESTORE_ADAPTER_H
#define XR_RESTORE_ADAPTER_H
#include "physical_window.h"
struct xr_status {
    unsigned long long session;
    unsigned upload_id;
    int busy, consumed, result, mtd_status;
    size_t retlen;
    uint64_t fail_addr;
    uint64_t next_offset, scope_end;
    unsigned verified_windows;
    int session_open;
    unsigned char upload_digest[32];
    struct pw_transaction transaction;
    /* Full-recovery session bookkeeping (ABI 2, appended). */
    uint64_t scope_start; /* data scope start; boot needs exactly PW_BOOT_END */
    int precheck;         /* 1 once the whole-session read-only sweep passed */
    int boot_window;      /* 1 while the single boot transaction is staged   */
    int boot_done;        /* 1 after the boot window verified: terminal      */
};
/* Singleton, single event-loop owner. No reset/retry API. Status is a copy.
 * event must service RX/timeouts only, never dispatch generic storage jobs.
 * All other mutation handlers MUST reject while xr_restore_reserved()!=0.
 * No endpoint or deployable capability is provided.
 *
 * Full-recovery session protocol (boot-lifetime, single shot):
 *  1. xr_restore_open: validates the target device and runs the read-only
 *     whole-session bad-block sweep over [0, end) - including the boot range
 *     - BEFORE session_open is granted. No erase can precede it structurally.
 *  2. xr_restore_begin/xr_restore_run: contiguous data windows covering
 *     [scope_start, scope_end) verbatim, each <= PW_MAX_PAYLOAD, each
 *     re-preflighted per window before its own erase.
 *  3. xr_restore_boot_begin/xr_restore_run: exactly one full [0, PW_BOOT_END)
 *     window, admitted only when scope_start == PW_BOOT_END, scope_end equals
 *     the device size and next_offset == scope_end (complete verified
 *     coverage; partial coverage or split boot writes are rejected). The
 *     boot window re-preflights its blocks before its erase.
 *  4. Boot success is terminal: no further window, no replay, and the
 *     reservation is held until reboot. Any failed window ends the session
 *     with no retry. */
int xr_restore_begin(const char *whole_target, unsigned long long session,
                     unsigned upload_id, uint64_t offset, const void *upload,
                     size_t length, const unsigned char digest[32],
                     int (*event)(void *), void *event_ctx);
/* Data windows only. Contiguous from scope_start; never touches [0, PW_BOOT_END). */
int xr_restore_open(const char *target, unsigned long long session,
                    uint64_t start, uint64_t end);
int xr_restore_boot_begin(const char *target, unsigned long long session,
                          unsigned upload_id, const void *upload,
                          size_t length, const unsigned char digest[32],
                          int (*event)(void *), void *event_ctx);
/* The single full 2 MiB boot window; last transaction of a full session. */
int xr_restore_upload_allowed(unsigned long long session);
int xr_restore_run(unsigned replies_pending);
int xr_restore_reserved(void);
void xr_restore_status(struct xr_status *out);
#ifdef XR_HOST_TEST
/* Host-test-only reboot emulation; never compiled into the recovery image. */
void xr_restore_host_reset(void);
#endif
#endif
