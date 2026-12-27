/**
 * @file noise_int.h
 * The symmetric-state steps that noise.c and noise_msg.c share (Noise section 5.2). Nothing outside security/noise*.c includes it.
 */
#ifndef TPP_LINK_SECURITY_NOISE_INT_H_
#define TPP_LINK_SECURITY_NOISE_INT_H_

#include <stdint.h>

#include "tpp/link/security/noise.h"

#ifdef __cplusplus
extern "C" {
#endif

/** MixHash(data): h = HASH(h || data). */
int32_t tpp_link_noise_mix_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *data, uint32_t len);

/** MixKey(ikm): ck, k = HKDF(ck, ikm, 2), in place; ikm may be k. */
int32_t tpp_link_noise_mix_key(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ikm, uint32_t len);

/** EncryptAndHash with the nonce 0: out gets len + 16 bytes (len bytes before any key); *out_len is the count; in and out may be the same buffer. */
int32_t tpp_link_noise_encrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *pt, uint32_t len, uint8_t *out, uint32_t *out_len);

/** DecryptAndHash with the nonce 0 of the len bytes ct into out (cap bytes); *out_len is the plaintext length. E_AUTH when the tag fails. */
int32_t tpp_link_noise_decrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ct, uint32_t len, uint8_t *out, uint32_t cap,
                                    uint32_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SECURITY_NOISE_INT_H_ */
