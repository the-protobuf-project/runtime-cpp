// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/check.c The checks that a device makes on an offered manifest, in
   the order of manifest.md section 3: the cheap checks first, the signature after the
   claims of the body that decide without it, the comparison of versions after the
   signature. The first failure gives the reason. @ingroup updates_core */
#include <string.h>

#include "tpp/updates/manifest.h"

/** True when the n bytes at p are all zero (in constant time). @param p the bytes
 * @param n how many @return 1 when all are zero, else 0 */
static int is_zero(const uint8_t *p, uint32_t n) {
    uint8_t acc = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        acc = (uint8_t)(acc | p[i]);
    }
    return acc == 0u;
}

/** Step 1: the attempt is allowed. @param f the facts of the device @return the reason of
 * the refusal, or TPP_UPDATES_REASON_NONE */
static uint32_t step1(const tpp_updates_offer_facts *f) {
    if (f->attempt_active) {
        return TPP_UPDATES_REASON_ATTEMPT_ACTIVE;
    }
    if (!f->confirmed) {
        return TPP_UPDATES_REASON_TRIAL_PENDING;
    }
    if (f->failures >= TPP_UPDATES_MAX_FAILURES) {
        return TPP_UPDATES_REASON_TOO_MANY_FAILURES;
    }
    if (f->gate == 1u) {
        return TPP_UPDATES_REASON_BUSY;
    }
    if (f->gate == 2u) {
        return TPP_UPDATES_REASON_BATTERY_LOW;
    }
    return TPP_UPDATES_REASON_NONE;
}

/** Step 2: length, magic, layout, flags, size. The length is checked by the reading.
 * @param body the body of the manifest @param m the manifest read from it @return
 * TPP_UPDATES_REASON_BAD_MANIFEST, or TPP_UPDATES_REASON_NONE */
static uint32_t step2(const uint8_t *body, const tpp_updates_manifest *m) {
    if (memcmp(body, "TPPUMNF1", 8) != 0 || m->layout != 1u || m->flags != 0u ||
        m->image_size == 0u) {
        return TPP_UPDATES_REASON_BAD_MANIFEST;
    }
    return TPP_UPDATES_REASON_NONE;
}

/** Steps 3 to 5: the algorithms, the target and the platform; product, hardware,
 * audience; the size. @param f the facts of the device @param c the crypto table (its
 * signature algorithms) @param m the manifest @return the reason of the refusal, or
 * TPP_UPDATES_REASON_NONE */
static uint32_t steps3to5(const tpp_updates_offer_facts *f,
                          const tpp_updates_crypto_ops *c,
                          const tpp_updates_manifest *m) {
    if (m->digest_alg != TPP_UPDATES_DIGEST_SHA256 || m->sig_alg >= 32u ||
        (c->sig_algs & (1u << m->sig_alg)) == 0u) {
        return TPP_UPDATES_REASON_UNSUPPORTED_ALG;
    }
    if (m->target != 0u) {
        return TPP_UPDATES_REASON_UNSUPPORTED_TARGET;
    }
    if (!f->trial_capable) {
        return TPP_UPDATES_REASON_UNSUPPORTED_PLATFORM;
    }
    if (memcmp(m->product_id, f->product_id, 16) != 0) {
        return TPP_UPDATES_REASON_WRONG_PRODUCT;
    }
    if (f->hw_rev >= 32u || (m->hw_mask & (1u << f->hw_rev)) == 0u) {
        return TPP_UPDATES_REASON_WRONG_HARDWARE;
    }
    if (!is_zero(m->audience, 16) && memcmp(m->audience, f->audience_id, 16) != 0) {
        return TPP_UPDATES_REASON_WRONG_AUDIENCE;
    }
    if (m->image_size > f->slot_capacity) {
        return TPP_UPDATES_REASON_TOO_LARGE;
    }
    return TPP_UPDATES_REASON_NONE;
}

/** Step 7: version, then the repair of the same version, the floor and the minimum. An
   equal version is a repair only when the digest of the running image is known (the last
   confirmed attempt has this version) and differs. @param f the facts of the device
   @param c the crypto table (its compare) @param m the manifest @return the reason of the
   refusal, or TPP_UPDATES_REASON_NONE */
static uint32_t step7(const tpp_updates_offer_facts *f, const tpp_updates_crypto_ops *c,
                      const tpp_updates_manifest *m) {
    const int32_t cmp = tpp_updates_version_compare(&m->version, &f->running);
    if (cmp < 0) {
        return TPP_UPDATES_REASON_DOWNGRADE;
    }
    if (cmp == 0) {
        if (!f->has_last ||
            tpp_updates_version_compare(&f->last_version, &f->running) != 0) {
            return TPP_UPDATES_REASON_SAME_IMAGE;
        }
        if (c->equal(c->user, m->image_digest, f->last_digest, 32u) != 0) {
            return TPP_UPDATES_REASON_SAME_IMAGE;
        }
    }
    if (m->security_version < f->security_floor) {
        return TPP_UPDATES_REASON_SECURITY_VERSION_LOW;
    }
    if (tpp_updates_version_compare(&f->running, &m->min_current_version) < 0) {
        return TPP_UPDATES_REASON_MIN_VERSION;
    }
    return TPP_UPDATES_REASON_NONE;
}

uint32_t tpp_updates_manifest_check(const tpp_updates_offer_facts *facts,
                                    const tpp_updates_crypto_ops *crypto,
                                    const uint8_t *body, uint32_t body_len,
                                    uint32_t key_id, const uint8_t *sig, uint32_t sig_len,
                                    tpp_updates_manifest *out) {
    tpp_updates_manifest m;
    uint32_t r = step1(facts);
    int32_t rc;
    if (r != TPP_UPDATES_REASON_NONE) {
        return r;
    }
    if (tpp_updates_manifest_read(body, body_len, &m) != TPP_UPDATES_OK) {
        return TPP_UPDATES_REASON_BAD_MANIFEST;
    }
    r = step2(body, &m);
    if (r != TPP_UPDATES_REASON_NONE) {
        return r;
    }
    if (out != NULL) {
        *out = m;
    }
    r = steps3to5(facts, crypto, &m);
    if (r != TPP_UPDATES_REASON_NONE) {
        return r;
    }
    rc = crypto->verify(crypto->user, m.sig_alg, key_id, body, body_len, sig, sig_len);
    if (rc == TPP_UPDATES_E_UNKNOWN_KEY) {
        return TPP_UPDATES_REASON_UNKNOWN_KEY;
    }
    if (rc != TPP_UPDATES_OK) {
        return TPP_UPDATES_REASON_BAD_SIGNATURE;
    }
    r = step7(facts, crypto, &m);
    if (r != TPP_UPDATES_REASON_NONE) {
        return r;
    }
    return TPP_UPDATES_REASON_NONE;
}
