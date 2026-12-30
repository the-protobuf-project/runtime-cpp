// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/noise_msg.c
 * The four messages of Noise_NNpsk0_25519_ChaChaPoly_SHA256 (Noise section 7: "-> psk, e"
 * then "<- e, ee"), built from the symmetric state of noise.c. Built only with
 * TPP_LINK_SECURITY. After a failure the state is not to be used again: the caller wipes
 * it (tpp_link_noise_wipe).
 * @ingroup link_security */
#include "tpp/link/core/options.h"
#include "tpp/link/security/noise_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/mem.h"

/** MixKey(DH(e, re)): the result goes into k, whose old value is not used again; the
 * library may reject re, and 32 zero bytes are rejected here (spec.md section 10.3), both
 * E_AUTH. @param n the Noise state @param c the crypto interface @return
 * TPP_LINK_NOISE_OK, TPP_LINK_NOISE_E_AUTH or TPP_LINK_NOISE_E_CRYPTO */
static int32_t mix_dh(tpp_link_noise *n, const tpp_link_crypto *c) {
    static const uint8_t zero[32] = {0};
    int32_t rc = c->dh(c->user, n->e, n->re, n->k);
    int32_t eq;
    if (rc != TPP_LINK_CRYPTO_OK) {
        return rc == TPP_LINK_CRYPTO_E_REJECTED ? TPP_LINK_NOISE_E_AUTH
                                                : TPP_LINK_NOISE_E_CRYPTO;
    }
    eq = c->equal(c->user, n->k, zero, 32u);
    rc = eq < 0 ? TPP_LINK_NOISE_E_CRYPTO
                : (eq == 1 ? TPP_LINK_NOISE_E_AUTH
                           : tpp_link_noise_mix_key(n, c, n->k, 32u));
    c->wipe(c->user, n->e, 32u);
    return rc;
}

/** The tokens e, write and read: MixHash and MixKey of a public key. @param n the Noise
 * state @param c the crypto interface @param pub the public key @return
 * TPP_LINK_NOISE_OK, or the failure of the step */
static int32_t mix_pub(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *pub) {
    int32_t rc = tpp_link_noise_mix_hash(n, c, pub, 32u);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_mix_key(n, c, pub, 32u) : rc;
}

int32_t tpp_link_noise_write(tpp_link_noise *n, const tpp_link_crypto *c, int dh,
                             const uint8_t *payload, uint32_t payload_len, uint8_t *out,
                             uint32_t cap, uint32_t *out_len) {
    uint32_t used = 0u;
    int32_t rc;
    if (n == NULL || c == NULL || out == NULL || out_len == NULL ||
        (payload == NULL && payload_len > 0u) || cap < 48u + payload_len) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = c->keypair(c->user, n->e, out) == TPP_LINK_CRYPTO_OK ? mix_pub(n, c, out)
                                                              : TPP_LINK_NOISE_E_CRYPTO;
    rc = (rc == TPP_LINK_NOISE_OK && dh != 0) ? mix_dh(n, c) : rc;
    rc = rc == TPP_LINK_NOISE_OK
             ? tpp_link_noise_encrypt_hash(n, c, payload, payload_len, &out[32], &used)
             : rc;
    *out_len = 32u + used;
    return rc;
}

int32_t tpp_link_noise_read(tpp_link_noise *n, const tpp_link_crypto *c, int dh,
                            const uint8_t *in, uint32_t len, uint8_t *payload,
                            uint32_t cap, uint32_t *payload_len) {
    int32_t rc;
    if (n == NULL || c == NULL || in == NULL || payload_len == NULL ||
        (payload == NULL && cap > 0u) || len < 48u) {
        return TPP_LINK_NOISE_E_ARG;
    }
    memcpy(n->re, in, 32u);
    rc = mix_pub(n, c, n->re);
    rc = (rc == TPP_LINK_NOISE_OK && dh != 0) ? mix_dh(n, c) : rc;
    return rc == TPP_LINK_NOISE_OK
               ? tpp_link_noise_decrypt_hash(n, c, &in[32], len - 32u, payload, cap,
                                             payload_len)
               : rc;
}

#endif /* TPP_LINK_SECURITY */
