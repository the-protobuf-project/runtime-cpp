// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/noise.c
 * The Noise symmetric state (Noise sections 5.1 to 5.3: MixHash, MixKey, MixKeyAndHash,
 * EncryptAndHash, DecryptAndHash, Split) and the HKDF of Noise section 4.3, all through
 * the crypto interface. Built only with TPP_LINK_SECURITY. The HKDF writes into the state
 * in place, so no function here holds a key on its stack but the 32-byte temporary key of
 * the HKDF.
 * @ingroup link_security */
#include "tpp/link/core/options.h"
#include "tpp/link/security/noise_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/mem.h"

/** The nonce of every handshake message: counter 0 (each EncryptAndHash follows a
 * MixKey). */
static const uint8_t NONCE0[12] = {0};

/* h = HASH(h || data). */
int32_t tpp_link_noise_mix_hash(tpp_link_noise *n, const tpp_link_crypto *c,
                                const uint8_t *data, uint32_t len) {
    return c->hash(c->user, n->h, 32u, data, len, n->h) == TPP_LINK_CRYPTO_OK
               ? TPP_LINK_NOISE_OK
               : TPP_LINK_NOISE_E_CRYPTO;
}

int32_t tpp_link_noise_hkdf(const tpp_link_crypto *c, const uint8_t *ck,
                            const uint8_t *ikm, uint32_t len, uint8_t *o1, uint8_t *o2,
                            uint8_t *o3) {
    uint8_t *const out[3] = {o1, o2, o3};
    uint8_t *const t =
        o3 != NULL ? o3 : o2; /* the temporary key lives in the last output, which the
                                 last step overwrites: no 32-byte temporary on the stack
                                 (security.h: out may overlap an input) */
    const uint8_t last = o3 != NULL ? 3u : 2u;
    uint8_t i = 0u;
    uint8_t ctr;
    const uint8_t *prev = NULL;
    int32_t rc = c->hmac(c->user, ck, 32u, ikm, len, NULL, 0u, t) == TPP_LINK_CRYPTO_OK
                     ? TPP_LINK_NOISE_OK
                     : TPP_LINK_NOISE_E_CRYPTO;
    while (rc == TPP_LINK_NOISE_OK && i < last) {
        ctr = (uint8_t)(i + 1u);
        rc = c->hmac(c->user, t, 32u, prev, prev != NULL ? 32u : 0u, &ctr, 1u, out[i]) ==
                     TPP_LINK_CRYPTO_OK
                 ? TPP_LINK_NOISE_OK
                 : TPP_LINK_NOISE_E_CRYPTO;
        prev = out[i++];
    }
    return rc;
}

int32_t tpp_link_noise_start(tpp_link_noise *n, const tpp_link_crypto *c,
                             const uint8_t *prologue, uint32_t len) {
    if (n == NULL || c == NULL || (prologue == NULL && len > 0u)) {
        return TPP_LINK_NOISE_E_ARG;
    }
    if (c->hash(c->user, (const uint8_t *)TPP_LINK_NOISE_NAME, TPP_LINK_NOISE_NAME_LEN,
                NULL, 0u, n->h) != TPP_LINK_CRYPTO_OK) {
        return TPP_LINK_NOISE_E_CRYPTO;
    }
    memcpy(n->ck, n->h, 32u);
    return tpp_link_noise_mix_hash(n, c, prologue, len);
}

/* MixKeyAndHash(psk): ck, temp_h, temp_k = HKDF(ck, psk, 3); h = HASH(h || temp_h); k =
 * temp_k. temp_h passes through e, which is not in use yet. */
int32_t tpp_link_noise_psk(tpp_link_noise *n, const tpp_link_crypto *c,
                           const uint8_t psk[32]) {
    int32_t rc = tpp_link_noise_hkdf(c, n->ck, psk, 32u, n->ck, n->e, n->k);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_mix_hash(n, c, n->e, 32u) : rc;
    c->wipe(c->user, n->e, 32u);
    return rc;
}

/* EncryptAndHash(pt) with the key k and the nonce 0: out gets len + 16 bytes; *out_len is
 * that count. pt and out may be one buffer. */
int32_t tpp_link_noise_encrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c,
                                    const uint8_t *pt, uint32_t len, uint8_t *out,
                                    uint32_t *out_len) {
    if (c->seal(c->user, n->k, NONCE0, n->h, 32u, pt, len, out) != TPP_LINK_CRYPTO_OK) {
        return TPP_LINK_NOISE_E_CRYPTO;
    }
    *out_len = len + 16u;
    return tpp_link_noise_mix_hash(n, c, out, *out_len);
}

/* DecryptAndHash(ct of len bytes): plaintext into out; *out_len is its length. A tag that
 * fails is E_AUTH. */
int32_t tpp_link_noise_decrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c,
                                    const uint8_t *ct, uint32_t len, uint8_t *out,
                                    uint32_t cap, uint32_t *out_len) {
    int32_t rc;
    if (len < 16u || len - 16u > cap) {
        return len < 16u ? TPP_LINK_NOISE_E_AUTH : TPP_LINK_NOISE_E_ARG;
    }
    rc = c->open(c->user, n->k, NONCE0, n->h, 32u, ct, len - 16u, out);
    if (rc != TPP_LINK_CRYPTO_OK) {
        return rc == TPP_LINK_CRYPTO_E_AUTH ? TPP_LINK_NOISE_E_AUTH
                                            : TPP_LINK_NOISE_E_CRYPTO;
    }
    *out_len = len - 16u;
    return tpp_link_noise_mix_hash(n, c, ct, len);
}

int32_t tpp_link_noise_split(tpp_link_noise *n, const tpp_link_crypto *c, uint8_t k1[32],
                             uint8_t k2[32]) {
    int32_t rc;
    if (n == NULL || c == NULL || k1 == NULL || k2 == NULL) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = tpp_link_noise_hkdf(c, n->ck, NULL, 0u, k1, k2, NULL);
    c->wipe(c->user, n->ck,
            64u); /* ck and k, the two fields of the state that hold secrets: e was wiped
                     after the DH, re is the peer's public value */
    return rc;
}

void tpp_link_noise_wipe(tpp_link_noise *n, const tpp_link_crypto *c) {
    c->wipe(c->user, n, (uint32_t)sizeof *n);
}

void tpp_link_noise_nonce(uint64_t counter, uint8_t nonce[12]) {
    uint32_t i;
    for (i = 0u; i < 4u; i++) {
        nonce[i] = 0u;
    }
    for (i = 0u; i < 8u; i++) {
        nonce[4u + i] = (uint8_t)(counter >> (8u * i));
    }
}

#endif /* TPP_LINK_SECURITY */
