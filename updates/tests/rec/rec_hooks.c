// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/rec/rec_hooks.c The recorder of the crypto table, the clock and
 * the device hooks (rec_note.h): a wrapper for each of their functions that records the
 * call and calls the real one. @ingroup updates_tests */
#include "updates/tests/rec/rec_note.h"

static tpp_updates_crypto_ops g_crypto, g_crypto_in;
static tpp_updates_clock_ops g_clock, g_clock_in;
static tpp_updates_hooks g_hooks, g_hooks_in;

/** SHA-256 context size, recorded. */
static uint32_t c_ctx(void *u) {
    (void)u;
    rec_note(C_CTX, 0u, 0u);
    return g_crypto_in.sha256_ctx_size(g_crypto_in.user);
}
/** SHA-256 start, recorded. */
static int32_t c_start(void *u, void *ctx) {
    (void)u;
    rec_note(C_START, 0u, 0u);
    return g_crypto_in.sha256_start(g_crypto_in.user, ctx);
}
/** SHA-256 update, recorded with the length and the CRC of the bytes. */
static int32_t c_update(void *u, void *ctx, const uint8_t *d, uint32_t len) {
    (void)u;
    rec_note(C_UPDATE, len, tpp_updates_crc32(d, len));
    return g_crypto_in.sha256_update(g_crypto_in.user, ctx, d, len);
}
/** SHA-256 finish, recorded with the first bytes of the digest. */
static int32_t c_finish(void *u, void *ctx, uint8_t out[32]) {
    int32_t rc;
    (void)u;
    rc = g_crypto_in.sha256_finish(g_crypto_in.user, ctx, out);
    rec_note(C_FINISH, out[0], out[31]);
    return rc;
}

/** Signature verify, recorded with the key id and the message length. */
static int32_t c_verify(void *u, uint32_t alg, uint32_t key, const uint8_t *m,
                        uint32_t ml, const uint8_t *s, uint32_t sl) {
    (void)u;
    rec_note(C_VERIFY, key, ml);
    return g_crypto_in.verify(g_crypto_in.user, alg, key, m, ml, s, sl);
}

/** Clock, recorded. */
static uint64_t k_now(void *u) {
    (void)u;
    rec_note(K_NOW, 0u, 0u);
    return g_clock_in.now_ms(g_clock_in.user);
}

/** Device hook precheck, recorded. */
static int32_t h_pre(void *u, uint32_t *retry) {
    (void)u;
    rec_note(H_PRE, 0u, 0u);
    return g_hooks_in.precheck(g_hooks_in.user, retry);
}
/** Device hook health, recorded. */
static int32_t h_health(void *u) {
    (void)u;
    rec_note(H_HEALTH, 0u, 0u);
    return g_hooks_in.health(g_hooks_in.user);
}
/** Device hook keep awake, recorded with on. */
static void h_awake(void *u, int on) {
    (void)u;
    rec_note(H_AWAKE, (uint32_t)on, 0u);
    g_hooks_in.keep_awake(g_hooks_in.user, on);
}
/** Device hook before reboot, recorded. */
static void h_before(void *u) {
    (void)u;
    rec_note(H_BEFORE, 0u, 0u);
    g_hooks_in.before_reboot(g_hooks_in.user);
}
/** Device hook record, recorded with the CRC of the record. */
static void h_record(void *u, const uint8_t r[96]) {
    (void)u;
    rec_note(H_RECORD, tpp_updates_crc32(r, 96u), 0u);
    g_hooks_in.on_record(g_hooks_in.user, r);
}

/** Replaces the crypto, clock and hooks tables of c with the recording ones. */
void rec_wrap_hooks(tpp_updates_config *c) {
    g_crypto_in = *c->crypto, g_clock_in = *c->clock, g_hooks_in = *c->hooks;
    g_crypto = g_crypto_in, g_clock = g_clock_in, g_hooks = g_hooks_in;
    g_crypto.sha256_ctx_size = c_ctx, g_crypto.sha256_start = c_start,
    g_crypto.sha256_update = c_update, g_crypto.sha256_finish = c_finish,
    g_crypto.verify = c_verify;
    g_clock.now_ms = k_now;
    g_hooks.precheck = h_pre, g_hooks.health = h_health, g_hooks.keep_awake = h_awake,
    g_hooks.before_reboot = h_before, g_hooks.on_record = h_record;
    c->crypto = &g_crypto, c->clock = &g_clock, c->hooks = &g_hooks;
}
