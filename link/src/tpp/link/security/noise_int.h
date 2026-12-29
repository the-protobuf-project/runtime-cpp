// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/security/noise_int.h
 * The symmetric-state steps that noise.c and noise_msg.c share (Noise section 5.2). Nothing outside security/noise*.c includes it.
 * @ingroup link_security */
#ifndef TPP_LINK_SECURITY_NOISE_INT_H_
#define TPP_LINK_SECURITY_NOISE_INT_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link/security/noise.h"

#ifdef __cplusplus
extern "C" {
#endif

/** MixHash(data): h = HASH(h || data). */
int32_t tpp_link_noise_mix_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *data, uint32_t len);

/**
 * Noise HKDF (section 4.3) of ck and ikm into o1, o2 and, when o3 is not NULL, o3: t = HMAC(ck, ikm), then o1 = HMAC(t, 1), o2 = HMAC(t, o1 || 2), o3 = HMAC(t, o2 || 3).
 * ck and ikm are read before anything is written, so o1 may be ck and o2 may be ikm; o1, o2 and o3 are three different buffers. The last output holds the temporary key
 * t until the last step overwrites it, so every HMAC call may have its output in the buffer of its key (security.h). E_CRYPTO when the interface fails; the outputs are then not to be used.
 */
int32_t tpp_link_noise_hkdf(const tpp_link_crypto *c, const uint8_t *ck, const uint8_t *ikm, uint32_t len, uint8_t *o1, uint8_t *o2, uint8_t *o3);

/** MixKey(ikm): ck, k = HKDF(ck, ikm, 2), in place; ikm may be k. */
static inline int32_t tpp_link_noise_mix_key(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ikm, uint32_t len) {
    return tpp_link_noise_hkdf(c, n->ck, ikm, len, n->ck, n->k, NULL);
}

/** EncryptAndHash with the nonce 0: out gets len + 16 bytes (len bytes before any key); *out_len is the count; in and out may be the same buffer. */
int32_t tpp_link_noise_encrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *pt, uint32_t len, uint8_t *out, uint32_t *out_len);

/** DecryptAndHash with the nonce 0 of the len bytes ct into out (cap bytes); *out_len is the plaintext length. E_AUTH when the tag fails. */
int32_t tpp_link_noise_decrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ct, uint32_t len, uint8_t *out, uint32_t cap,
                                    uint32_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SECURITY_NOISE_INT_H_ */
