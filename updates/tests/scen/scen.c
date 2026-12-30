// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/scen.c The scenarios: setup, restart and the steps of the
 * core; the updater is in host.c, the invariants in invariants.c. @ingroup updates_tests
 */
#include "updates/tests/scen/scen.h"

#include <stdio.h>
#include <string.h>

static const uint8_t kOld[8] = {1, 0, 0, 0, 1, 0, 0, 0},
                     kNew[8] = {1, 0, 0, 0, 2, 0, 0, 0};
static const uint8_t kSeed[32] = {0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba,
                                  0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4, 0x44, 0x49,
                                  0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac,
                                  0x03, 0x1c, 0xae, 0x7f, 0x60}; /* RFC 8032 section 7.1,
                                                                    TEST 1: a published
                                                                    test key */

uint32_t scen_failures;
void (*scen_wrap)(tpp_updates_config *c);

/** Prints a failed check (the first twenty only) and counts it in scen_failures. */
void scen_fail(const char *file, int line, const char *text) {
    if (scen_failures < 20u) {
        (void)printf("FAIL %s line %d: %s\n", file, line,
                     text); /* the first twenty only: a broken core fails every run */
    }
    scen_failures++;
}

/** Builds the scenario: the device, the old and the new image, and the signed manifest;
 * 0, or -1. */
int scen_setup(scen *s, uint32_t profile, uint32_t erase_size, uint32_t new_size) {
    tpp_updates_manifest m;
    uint8_t ctx[TPP_UPDATES_SHA256_CTX_MAX];
    const uint32_t region = erase_size >= 65536u ? erase_size : 32768u;
    memset(s, 0, sizeof *s);
    s->new_size = new_size, s->erase = erase_size, s->profile = profile, s->attempt = 7u;
    for (uint32_t i = 0u; i < SCEN_OLD_SIZE; i++) {
        s->old_img[i] = (uint8_t)(i * 7u + 1u);
    }
    for (uint32_t i = 0u; i < new_size; i++) {
        s->new_img[i] = (uint8_t)(i * 13u + (i >> 8) + 5u);
    }
    if (fake_dev_init(&s->d, profile, region, erase_size, 2u,
                      erase_size <= 256u ? 6u : 2u) != 0) {
        return -1;
    }
    fake_dev_install(&s->d, 0u, s->old_img, SCEN_OLD_SIZE, kOld);
    fake_dev_expect(&s->d, 1u, s->new_img, new_size, kNew);
    memset(&m, 0, sizeof m);
    m.struct_size = (uint32_t)sizeof m, m.abi_version = TPP_UPDATES_ABI_VERSION,
    m.layout = 1u, m.digest_alg = 1u, m.sig_alg = TPP_UPDATES_SIG_ED25519,
    m.image_size = new_size;
    s->d.crypto.sha256_start(s->d.crypto.user, ctx);
    s->d.crypto.sha256_update(s->d.crypto.user, ctx, s->new_img, new_size);
    s->d.crypto.sha256_finish(s->d.crypto.user, ctx, m.image_digest);
    m.version = tpp_updates_version_read(kNew), m.security_version = 3u,
    m.hw_mask = 0xFFFFu;
    memset(m.product_id, 0x50, 16);
    if (tpp_updates_manifest_write(&m, s->body) != 0 ||
        tpp_test_ed25519_sign(kSeed, s->body, 108u, s->sig) != 0) {
        return -1;
    }
    return 0;
}

/** Frees the flash. */
void scen_free(scen *s) {
    fake_dev_free(&s->d);
}

/** Restarts the fakes and fills *out with the configuration to make the core with. */
void scen_prepare(scen *s, uint32_t reason, int first, tpp_updates_config *out) {
    tpp_updates_config *c = out;
    memset(c, 0, sizeof *c);
    c->struct_size = (uint32_t)sizeof *c, c->abi_version = TPP_UPDATES_ABI_VERSION;
    c->boot = &s->d.boot.ops, c->slot = &s->d.slot.ops, c->store = &s->d.store.ops,
    c->crypto = &s->d.crypto, c->clock = &s->d.clock, c->hooks = &s->d.hooks;
    memset(c->product_id, 0x50, 16);
    c->staging_count = 2u, c->max_chunk = 192u;
    c->confirm.mode = TPP_UPDATES_CONFIRM_HOST_OR_SELF, c->confirm.healthy_ms = 600000u,
    c->confirm.trial_timeout_ms = 1800000u;
    if (first) {
        fake_dev_start(&s->d);
    } else {
        fake_dev_restart(&s->d, reason);
    }
    s->restores++;
    if (scen_wrap != NULL) {
        scen_wrap(c); /* a test that watches the calls of the core to the platform */
    }
}

/** Makes a new core over the same flash and starts it, first or after a restart for
 * reason; 0, or -1. */
int scen_restart(scen *s, uint32_t reason, int first) {
    tpp_updates_config c;
    scen_prepare(s, reason, first, &c);
    if ((uint32_t)tpp_updates_memory_size(&c) > sizeof s->mem) {
        return -1;
    }
    if (tpp_updates_init(s->mem, (uint32_t)sizeof s->mem, &c, &s->u) != 0) {
        return -1;
    }
    return tpp_updates_start(s->u) == 0 ? 0 : -1;
}

/** One poll of the core, the clock moved to the time it asks for; 1 when it had something
 * to do now, else 0. */
int scen_step(scen *s) {
    const uint64_t t = tpp_updates_poll(s->u);
    if (t == 0u) {
        return 1;
    }
    if (t != UINT64_MAX && t > s->d.now_ms) {
        s->d.now_ms = t;
    }
    return 0;
}

/** The status of the core (a failed read counts as a failed check). */
tpp_updates_status scen_status(scen *s) {
    tpp_updates_status st;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    SCEN_CHECK(tpp_updates_status_get(s->u, &st) == 0);
    return st;
}

/** 1 when the running image has the new version, else 0. */
int scen_running_new(scen *s) {
    tpp_updates_boot_info bi;
    memset(&bi, 0, sizeof bi);
    bi.struct_size = (uint32_t)sizeof bi, bi.abi_version = TPP_UPDATES_ABI_VERSION;
    s->d.boot.ops.info(s->d.boot.ops.user, &bi);
    return memcmp(bi.running_version, kNew, 8) == 0;
}
