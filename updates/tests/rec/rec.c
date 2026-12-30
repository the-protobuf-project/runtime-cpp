// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/rec/rec.c The recorder: see rec.h. A wrapper for each function of each table: it records the call and calls the real one. @ingroup updates_tests */
#include "updates/tests/rec/rec.h"

#include <string.h>

static rec_log *g_log;
static tpp_updates_boot_ops g_boot, g_boot_in;
static tpp_updates_slot_ops g_slot, g_slot_in;
static tpp_updates_store_ops g_store, g_store_in;
static tpp_updates_crypto_ops g_crypto, g_crypto_in;
static tpp_updates_clock_ops g_clock, g_clock_in;
static tpp_updates_hooks g_hooks, g_hooks_in;

enum {
    B_INFO = 1,
    B_MARK,
    B_CONFIRM,
    B_ROLLBACK,
    B_CANCEL,
    B_REBOOT,
    S_INFO,
    S_BEGIN,
    S_WRITE,
    S_SYNC,
    S_TAG,
    S_READ,
    S_FINISH,
    S_ERASE,
    T_APPEND,
    T_READ,
    T_BLOB_W,
    T_BLOB_R,
    C_CTX,
    C_START,
    C_UPDATE,
    C_FINISH,
    C_VERIFY,
    K_NOW,
    H_PRE,
    H_HEALTH,
    H_AWAKE,
    H_BEFORE,
    H_RECORD
};

/** Notes one call: keeps the first REC_KEPT, and folds every call into the hash of the run (FNV-1a). */
static void note(uint32_t fn, uint32_t a, uint32_t b) {
    if (g_log->count < REC_KEPT) {
        g_log->kept[g_log->count] = (fn << 24) | (a & 0xFFFFFFu);
    }
    g_log->count++;
    g_log->hash = (g_log->hash ^ ((uint64_t)fn << 56 | (uint64_t)a << 24 | b)) * 0x100000001B3ull;
}

#define BOOT0(NAME, FN)                        \
    static int32_t NAME(void *u) {             \
        (void)u;                               \
        note(FN, 0u, 0u);                      \
        return g_boot_in.NAME(g_boot_in.user); \
    }
/** Boot info, recorded. */
static int32_t b_info(void *u, tpp_updates_boot_info *o) {
    (void)u;
    note(B_INFO, 0u, 0u);
    return g_boot_in.info(g_boot_in.user, o);
}
/** Boot mark trial of slot s, recorded. */
static int32_t b_mark(void *u, uint8_t s) {
    (void)u;
    note(B_MARK, s, 0u);
    return g_boot_in.mark_trial(g_boot_in.user, s);
}
BOOT0(confirm, B_CONFIRM)
BOOT0(request_rollback, B_ROLLBACK)
BOOT0(cancel_trial, B_CANCEL)
BOOT0(reboot, B_REBOOT)

/** Slot info, recorded. */
static int32_t s_info(void *u, tpp_updates_slot_info *o) {
    (void)u;
    note(S_INFO, 0u, 0u);
    return g_slot_in.info(g_slot_in.user, o);
}
/** Slot begin, recorded with the size and the resume point. */
static int32_t s_begin(void *u, uint32_t size, uint32_t at) {
    (void)u;
    note(S_BEGIN, size, at);
    return g_slot_in.begin(g_slot_in.user, size, at);
}
/** Slot write, recorded with the offset and length. */
static int32_t s_write(void *u, uint32_t off, const uint8_t *d, uint32_t len) {
    (void)u;
    note(S_WRITE, off, len);
    return g_slot_in.write(g_slot_in.user, off, d, len);
}
/** Slot sync, recorded with the durable bytes it answered. */
static int32_t s_sync(void *u, uint32_t *durable) {
    int32_t rc;
    (void)u;
    rc = g_slot_in.sync(g_slot_in.user, durable);
    note(S_SYNC, *durable, 0u);
    return rc;
}
/** Slot tag, recorded. */
static int32_t s_tag(void *u, uint32_t *tag) {
    (void)u;
    note(S_TAG, 0u, 0u);
    return g_slot_in.image_tag(g_slot_in.user, tag);
}
/** Slot read, recorded with the offset and length. */
static int32_t s_read(void *u, uint32_t off, uint8_t *o, uint32_t len) {
    (void)u;
    note(S_READ, off, len);
    return g_slot_in.read(g_slot_in.user, off, o, len);
}
/** Slot finish, recorded. */
static int32_t s_finish(void *u) {
    (void)u;
    note(S_FINISH, 0u, 0u);
    return g_slot_in.finish(g_slot_in.user);
}
/** Slot erase, recorded. */
static int32_t s_erase(void *u) {
    (void)u;
    note(S_ERASE, 0u, 0u);
    return g_slot_in.erase(g_slot_in.user);
}

/** Store append, recorded with the log and the CRC of the cell. */
static int32_t t_append(void *u, uint32_t log, const uint8_t cell[96]) {
    (void)u;
    note(T_APPEND, log, tpp_updates_crc32(cell, 96u));
    return g_store_in.log_append(g_store_in.user, log, cell);
}
/** Store read, recorded with the log and the index. */
static int32_t t_read(void *u, uint32_t log, uint32_t i, uint8_t cell[96]) {
    (void)u;
    note(T_READ, log, i);
    return g_store_in.log_read(g_store_in.user, log, i, cell);
}
/** Store blob write, recorded with the length and the CRC of the blob. */
static int32_t t_blob_w(void *u, const uint8_t *b, uint32_t len) {
    (void)u;
    note(T_BLOB_W, len, tpp_updates_crc32(b, len));
    return g_store_in.blob_write(g_store_in.user, b, len);
}
/** Store blob read, recorded with the room given. */
static int32_t t_blob_r(void *u, uint8_t *o, uint32_t cap, uint32_t *len) {
    (void)u;
    note(T_BLOB_R, cap, 0u);
    return g_store_in.blob_read(g_store_in.user, o, cap, len);
}

/** SHA-256 context size, recorded. */
static uint32_t c_ctx(void *u) {
    (void)u;
    note(C_CTX, 0u, 0u);
    return g_crypto_in.sha256_ctx_size(g_crypto_in.user);
}
/** SHA-256 start, recorded. */
static int32_t c_start(void *u, void *ctx) {
    (void)u;
    note(C_START, 0u, 0u);
    return g_crypto_in.sha256_start(g_crypto_in.user, ctx);
}
/** SHA-256 update, recorded with the length and the CRC of the bytes. */
static int32_t c_update(void *u, void *ctx, const uint8_t *d, uint32_t len) {
    (void)u;
    note(C_UPDATE, len, tpp_updates_crc32(d, len));
    return g_crypto_in.sha256_update(g_crypto_in.user, ctx, d, len);
}
/** SHA-256 finish, recorded with the first bytes of the digest. */
static int32_t c_finish(void *u, void *ctx, uint8_t out[32]) {
    int32_t rc;
    (void)u;
    rc = g_crypto_in.sha256_finish(g_crypto_in.user, ctx, out);
    note(C_FINISH, out[0], out[31]);
    return rc;
}

/** Signature verify, recorded with the key id and the message length. */
static int32_t c_verify(void *u, uint32_t alg, uint32_t key, const uint8_t *m, uint32_t ml, const uint8_t *s, uint32_t sl) {
    (void)u;
    note(C_VERIFY, key, ml);
    return g_crypto_in.verify(g_crypto_in.user, alg, key, m, ml, s, sl);
}

/** Clock, recorded. */
static uint64_t k_now(void *u) {
    (void)u;
    note(K_NOW, 0u, 0u);
    return g_clock_in.now_ms(g_clock_in.user);
}

/** Device hook precheck, recorded. */
static int32_t h_pre(void *u, uint32_t *retry) {
    (void)u;
    note(H_PRE, 0u, 0u);
    return g_hooks_in.precheck(g_hooks_in.user, retry);
}
/** Device hook health, recorded. */
static int32_t h_health(void *u) {
    (void)u;
    note(H_HEALTH, 0u, 0u);
    return g_hooks_in.health(g_hooks_in.user);
}
/** Device hook keep awake, recorded with on. */
static void h_awake(void *u, int on) {
    (void)u;
    note(H_AWAKE, (uint32_t)on, 0u);
    g_hooks_in.keep_awake(g_hooks_in.user, on);
}
/** Device hook before reboot, recorded. */
static void h_before(void *u) {
    (void)u;
    note(H_BEFORE, 0u, 0u);
    g_hooks_in.before_reboot(g_hooks_in.user);
}
/** Device hook record, recorded with the CRC of the record. */
static void h_record(void *u, const uint8_t r[96]) {
    (void)u;
    note(H_RECORD, tpp_updates_crc32(r, 96u), 0u);
    g_hooks_in.on_record(g_hooks_in.user, r);
}

/** Starts a new record log and makes it the one the wrapped ops write to. */
void rec_start(rec_log *log) {
    memset(log, 0, sizeof *log);
    log->hash = 0xCBF29CE484222325ull;
    g_log = log;
}

/** Replaces every op of the configuration with one that records the call and then calls the original. */
void rec_wrap(tpp_updates_config *c) {
    g_boot_in = *c->boot, g_slot_in = *c->slot, g_store_in = *c->store, g_crypto_in = *c->crypto, g_clock_in = *c->clock, g_hooks_in = *c->hooks;
    g_boot = g_boot_in, g_slot = g_slot_in, g_store = g_store_in, g_crypto = g_crypto_in, g_clock = g_clock_in, g_hooks = g_hooks_in;
    g_boot.info = b_info, g_boot.mark_trial = b_mark, g_boot.confirm = confirm, g_boot.request_rollback = request_rollback, g_boot.cancel_trial = cancel_trial,
    g_boot.reboot = reboot;
    g_slot.info = s_info, g_slot.begin = s_begin, g_slot.write = s_write, g_slot.sync = s_sync, g_slot.image_tag = s_tag, g_slot.read = s_read,
    g_slot.finish = s_finish, g_slot.erase = s_erase;
    g_store.log_append = t_append, g_store.log_read = t_read, g_store.blob_write = t_blob_w, g_store.blob_read = t_blob_r;
    g_crypto.sha256_ctx_size = c_ctx, g_crypto.sha256_start = c_start, g_crypto.sha256_update = c_update, g_crypto.sha256_finish = c_finish,
    g_crypto.verify = c_verify;
    g_clock.now_ms = k_now;
    g_hooks.precheck = h_pre, g_hooks.health = h_health, g_hooks.keep_awake = h_awake, g_hooks.before_reboot = h_before, g_hooks.on_record = h_record;
    c->boot = &g_boot, c->slot = &g_slot, c->store = &g_store, c->crypto = &g_crypto, c->clock = &g_clock, c->hooks = &g_hooks;
}
