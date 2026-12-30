// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/rec/rec.c The recorder: see rec.h. A wrapper for each function of
 * each table: it records the call and calls the real one. The boot, slot and store tables
 * are here; the crypto, clock and hooks in rec_hooks.c. @ingroup updates_tests */
#include "updates/tests/rec/rec.h"

#include <string.h>

#include "updates/tests/rec/rec_note.h"

static rec_log *g_log;
static tpp_updates_boot_ops g_boot, g_boot_in;
static tpp_updates_slot_ops g_slot, g_slot_in;
static tpp_updates_store_ops g_store, g_store_in;

/** Notes one call: keeps the first REC_KEPT, and folds every call into the hash of the
 * run (FNV-1a). */
void rec_note(uint32_t fn, uint32_t a, uint32_t b) {
    if (g_log->count < REC_KEPT) {
        g_log->kept[g_log->count] = (fn << 24) | (a & 0xFFFFFFu);
    }
    g_log->count++;
    g_log->hash =
        (g_log->hash ^ ((uint64_t)fn << 56 | (uint64_t)a << 24 | b)) * 0x100000001B3ull;
}

#define BOOT0(NAME, FN)                        \
    static int32_t NAME(void *u) {             \
        (void)u;                               \
        rec_note(FN, 0u, 0u);                  \
        return g_boot_in.NAME(g_boot_in.user); \
    }
/** Boot info, recorded. */
static int32_t b_info(void *u, tpp_updates_boot_info *o) {
    (void)u;
    rec_note(B_INFO, 0u, 0u);
    return g_boot_in.info(g_boot_in.user, o);
}
/** Boot mark trial of slot s, recorded. */
static int32_t b_mark(void *u, uint8_t s) {
    (void)u;
    rec_note(B_MARK, s, 0u);
    return g_boot_in.mark_trial(g_boot_in.user, s);
}
BOOT0(confirm, B_CONFIRM)
BOOT0(request_rollback, B_ROLLBACK)
BOOT0(cancel_trial, B_CANCEL)
BOOT0(reboot, B_REBOOT)

/** Slot info, recorded. */
static int32_t s_info(void *u, tpp_updates_slot_info *o) {
    (void)u;
    rec_note(S_INFO, 0u, 0u);
    return g_slot_in.info(g_slot_in.user, o);
}
/** Slot begin, recorded with the size and the resume point. */
static int32_t s_begin(void *u, uint32_t size, uint32_t at) {
    (void)u;
    rec_note(S_BEGIN, size, at);
    return g_slot_in.begin(g_slot_in.user, size, at);
}
/** Slot write, recorded with the offset and length. */
static int32_t s_write(void *u, uint32_t off, const uint8_t *d, uint32_t len) {
    (void)u;
    rec_note(S_WRITE, off, len);
    return g_slot_in.write(g_slot_in.user, off, d, len);
}
/** Slot sync, recorded with the durable bytes it answered. */
static int32_t s_sync(void *u, uint32_t *durable) {
    int32_t rc;
    (void)u;
    rc = g_slot_in.sync(g_slot_in.user, durable);
    rec_note(S_SYNC, *durable, 0u);
    return rc;
}
/** Slot tag, recorded. */
static int32_t s_tag(void *u, uint32_t *tag) {
    (void)u;
    rec_note(S_TAG, 0u, 0u);
    return g_slot_in.image_tag(g_slot_in.user, tag);
}
/** Slot read, recorded with the offset and length. */
static int32_t s_read(void *u, uint32_t off, uint8_t *o, uint32_t len) {
    (void)u;
    rec_note(S_READ, off, len);
    return g_slot_in.read(g_slot_in.user, off, o, len);
}
/** Slot finish, recorded. */
static int32_t s_finish(void *u) {
    (void)u;
    rec_note(S_FINISH, 0u, 0u);
    return g_slot_in.finish(g_slot_in.user);
}
/** Slot erase, recorded. */
static int32_t s_erase(void *u) {
    (void)u;
    rec_note(S_ERASE, 0u, 0u);
    return g_slot_in.erase(g_slot_in.user);
}

/** Store append, recorded with the log and the CRC of the cell. */
static int32_t t_append(void *u, uint32_t log, const uint8_t cell[96]) {
    (void)u;
    rec_note(T_APPEND, log, tpp_updates_crc32(cell, 96u));
    return g_store_in.log_append(g_store_in.user, log, cell);
}
/** Store read, recorded with the log and the index. */
static int32_t t_read(void *u, uint32_t log, uint32_t i, uint8_t cell[96]) {
    (void)u;
    rec_note(T_READ, log, i);
    return g_store_in.log_read(g_store_in.user, log, i, cell);
}
/** Store blob write, recorded with the length and the CRC of the blob. */
static int32_t t_blob_w(void *u, const uint8_t *b, uint32_t len) {
    (void)u;
    rec_note(T_BLOB_W, len, tpp_updates_crc32(b, len));
    return g_store_in.blob_write(g_store_in.user, b, len);
}
/** Store blob read, recorded with the room given. */
static int32_t t_blob_r(void *u, uint8_t *o, uint32_t cap, uint32_t *len) {
    (void)u;
    rec_note(T_BLOB_R, cap, 0u);
    return g_store_in.blob_read(g_store_in.user, o, cap, len);
}

/** Starts a new record log and makes it the one the wrapped ops write to. */
void rec_start(rec_log *log) {
    memset(log, 0, sizeof *log);
    log->hash = 0xCBF29CE484222325ull;
    g_log = log;
}

/** Replaces every op of the configuration with one that records the call and then calls
 * the original (rec_wrap_hooks does the crypto, clock and hooks). */
void rec_wrap(tpp_updates_config *c) {
    g_boot_in = *c->boot, g_slot_in = *c->slot, g_store_in = *c->store;
    g_boot = g_boot_in, g_slot = g_slot_in, g_store = g_store_in;
    g_boot.info = b_info, g_boot.mark_trial = b_mark, g_boot.confirm = confirm,
    g_boot.request_rollback = request_rollback, g_boot.cancel_trial = cancel_trial,
    g_boot.reboot = reboot;
    g_slot.info = s_info, g_slot.begin = s_begin, g_slot.write = s_write,
    g_slot.sync = s_sync, g_slot.image_tag = s_tag, g_slot.read = s_read,
    g_slot.finish = s_finish, g_slot.erase = s_erase;
    g_store.log_append = t_append, g_store.log_read = t_read,
    g_store.blob_write = t_blob_w, g_store.blob_read = t_blob_r;
    c->boot = &g_boot, c->slot = &g_slot, c->store = &g_store;
    rec_wrap_hooks(c);
}
