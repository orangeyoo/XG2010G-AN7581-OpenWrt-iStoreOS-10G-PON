#include "physical_window.h"
#ifdef __UBOOT__
#include <malloc.h>
#include <linux/string.h>
#else
#include <stdlib.h>
#include <string.h>
#endif

int pw_preflight_range(const struct pw_ops *o, const struct pw_geometry *g,
                       uint64_t start, uint64_t end)
{
    uint64_t pos;
    int bad;

    if (!o || !g || !o->is_bad || !g->erase || !g->size ||
        g->size % g->erase || start % g->erase || end % g->erase ||
        start >= end || end > g->size)
        return PW_INVALID;
    /* Read-only sweep: no erase, no write, no address skipping. */
    for (pos = start; pos < end; pos += g->erase) {
        bad = o->is_bad(o->ctx, pos);
        if (bad)
            return bad > 0 ? PW_BAD_BLOCK : PW_IO;
    }
    return PW_OK;
}

int pw_execute(struct pw_transaction *t, const struct pw_geometry *g,
               const struct pw_ops *o, uint64_t off, const void *data,
               size_t len, const unsigned char expected[32])
{
    unsigned char *upload = NULL, *readback = NULL, digest[32];
    size_t pos, done;
    int rc = PW_INVALID, bad;
    if (!t) return PW_INVALID;
    if (t->state != PW_READY) return PW_STATE;
    t->state = PW_PREFLIGHT;
    t->offset = off;
    t->length = len;
    memset(t->upload_sha256, 0, 32);
    memset(t->readback_sha256, 0, 32);
    if (!g || !o || !data || !expected || !o->is_bad || !o->erase ||
        !o->write || !o->read || !o->sha256 || !g->page || !g->erase ||
        g->erase % g->page || !g->size || g->size % g->erase)
        goto out;
    if (!g->boot_scope) {
        /* Data windows: scope strictly above the boot area with the
         * standing per-window payload cap. The boot branch below is the
         * only sanctioned 2 MiB exception; this cap is never raised here. */
        if (g->allowed_start < PW_BOOT_END ||
            g->allowed_start % g->erase || g->allowed_end % g->erase ||
            g->allowed_start >= g->allowed_end || g->allowed_end > g->size ||
            !g->max_payload || g->max_payload > PW_MAX_PAYLOAD ||
            g->max_payload % g->erase ||
            !len || len > g->max_payload || len % g->erase ||
            off % g->erase || off < g->allowed_start || off >= g->allowed_end ||
            (uint64_t)len > g->allowed_end - off)
            goto out;
    } else {
        /* Boot window: exactly one full [0, PW_BOOT_END) transaction at
         * fixed physical addresses. Split or partial boot writes are
         * structurally rejected here. */
        if (g->allowed_start != 0 || g->allowed_end != PW_BOOT_END ||
            g->size < PW_BOOT_END || PW_BOOT_END % g->erase ||
            g->max_payload != PW_BOOT_END ||
            off != 0 || len != PW_BOOT_END)
            goto out;
    }
    /* Snapshot upload before callbacks; readback never aliases upload. Two
     * bounded buffers (data windows 2 MiB total, boot window 4 MiB total).
     * No allocation after erase begins. */
    upload = malloc(len);
    readback = malloc(len);
    if (!upload || !readback) { rc = PW_MEMORY; goto out; }
    memcpy(upload, data, len);
    memcpy(digest, expected, sizeof(digest));
    if (o->sha256(o->ctx, upload, len, t->upload_sha256)) {
        rc = PW_HASH; goto out;
    }
    if (memcmp(digest, t->upload_sha256, 32)) { rc = PW_HASH; goto out; }
    /* Per-window preflight: this window's bad blocks are re-checked at the
     * exact fixed addresses BEFORE its first erase; nothing is skipped.
     * This is a per-window recheck, not the whole-session preflight; the
     * session-level sweep is pw_preflight_range and must already have
     * passed before the session's first erase. */
    for (pos = 0; pos < len; pos += g->erase) {
        bad = o->is_bad(o->ctx, off + pos);
        if (bad) { rc = bad > 0 ? PW_BAD_BLOCK : PW_IO; goto out; }
    }
    /* The first erase may have taken effect even when its callback fails. */
    t->state = PW_UNCERTAIN;
    rc = PW_IO;
    for (pos = 0; pos < len; pos += g->erase)
        if (o->erase(o->ctx, off + pos, g->erase)) goto out;
    for (pos = 0; pos < len; pos += g->page) {
        done = 0;
        if (o->write(o->ctx, off + pos, upload + pos, g->page, &done) ||
            done != g->page) goto out;
    }
    for (pos = 0; pos < len; pos += g->page) {
        done = 0;
        if (o->read(o->ctx, off + pos, readback + pos, g->page, &done) ||
            done != g->page) goto out;
    }
    if (o->sha256(o->ctx, readback, len, t->readback_sha256)) {
        rc = PW_HASH; goto out;
    }
    if (memcmp(t->upload_sha256, t->readback_sha256, 32)) {
        rc = PW_MISMATCH; goto out;
    }
    t->state = PW_VERIFIED;
    rc = PW_OK;
out:
    if (t->state == PW_PREFLIGHT) t->state = PW_REJECTED;
    free(readback);
    free(upload);
    return rc;
}
