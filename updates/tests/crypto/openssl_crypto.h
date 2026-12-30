// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/crypto/openssl_crypto.h The test provider of the updates tests:
   SHA-256 and Ed25519 from libcrypto of OpenSSL 3, behind tpp_updates_crypto_ops. Not
   shipped; a device links its own library. The key table holds public keys only (the RFC
   8032 section 7.1 TEST 1 key and the second test key of the vector files); nothing here
   creates or stores a key. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_OPENSSL_CRYPTO_H_
#define TPP_UPDATES_TESTS_OPENSSL_CRYPTO_H_

#include <stdint.h>

#include "tpp/updates/crypto.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The most public keys of a table. */
#define TPP_TEST_KEYS_MAX 8u

/** A table of public keys: the key_id, the algorithm and the 32 bytes of each. */
typedef struct tpp_test_keys {
    uint32_t n;                         /**< keys in the table */
    uint32_t id[TPP_TEST_KEYS_MAX];     /**< key_id of each */
    uint32_t alg[TPP_TEST_KEYS_MAX];    /**< algorithm of each (TPP_UPDATES_SIG_*) */
    uint8_t pub[TPP_TEST_KEYS_MAX][32]; /**< public key of each */
} tpp_test_keys;

/** Adds a key to the table; 0, or -1 when the table is full. */
int32_t tpp_test_keys_add(tpp_test_keys *keys, uint32_t id, uint32_t alg,
                          const uint8_t pub[32]);
/** Fills ops with SHA-256 and Ed25519 (sig_algs bit 1) over libcrypto; keys is the table
 * that verify looks keys up in and must outlive ops. */
void tpp_test_crypto(tpp_updates_crypto_ops *ops, tpp_test_keys *keys);
/** Signs msg with the Ed25519 private key of the 32-byte seed (RFC 8032): 0, or -1. For
 * the TEST keys of the vector files only; no key of a product is ever given to it. */
int32_t tpp_test_ed25519_sign(const uint8_t seed[32], const uint8_t *msg,
                              uint32_t msg_len, uint8_t sig[64]);
/** Verifies an Ed25519 signature over msg with the public key pub, with no table: 1 when
 * it verifies, else 0. A signature of any length but 64 does not verify. */
int32_t tpp_test_ed25519_verify(const uint8_t pub[32], const uint8_t *msg,
                                uint32_t msg_len, const uint8_t *sig, uint32_t sig_len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_OPENSSL_CRYPTO_H_ */
