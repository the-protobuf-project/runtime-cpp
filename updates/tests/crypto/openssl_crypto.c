// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/crypto/openssl_crypto.c The test provider over libcrypto of
   OpenSSL 3; see openssl_crypto.h. The legacy SHA256_CTX is used because its size is
   fixed and it needs no allocation: a hash that a power cut abandons leaks nothing.
   @ingroup updates_tests */
#define OPENSSL_SUPPRESS_DEPRECATED 1
#include "updates/tests/crypto/openssl_crypto.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <string.h>

/** Adds a key to the table; 0, or -1 when the table is full. */
int32_t tpp_test_keys_add(tpp_test_keys *keys, uint32_t id, uint32_t alg,
                          const uint8_t pub[32]) {
    if (keys->n >= TPP_TEST_KEYS_MAX) {
        return -1;
    }
    keys->id[keys->n] = id;
    keys->alg[keys->n] = alg;
    memcpy(keys->pub[keys->n], pub, 32);
    keys->n++;
    return 0;
}

/** SHA-256: the size of the hash context, an OpenSSL SHA256_CTX. */
static uint32_t ctx_size(void *user) {
    (void)user;
    return (uint32_t)sizeof(SHA256_CTX);
}

/** SHA-256: starts a hash in ctx. */
static int32_t sha_start(void *user, void *ctx) {
    (void)user;
    return SHA256_Init((SHA256_CTX *)ctx) == 1 ? TPP_UPDATES_OK : TPP_UPDATES_E_IO;
}

/** SHA-256: adds len bytes to the hash. */
static int32_t sha_update(void *user, void *ctx, const uint8_t *data, uint32_t len) {
    (void)user;
    return SHA256_Update((SHA256_CTX *)ctx, data, len) == 1 ? TPP_UPDATES_OK
                                                            : TPP_UPDATES_E_IO;
}

/** SHA-256: the 32-byte digest. */
static int32_t sha_finish(void *user, void *ctx, uint8_t out[32]) {
    (void)user;
    return SHA256_Final(out, (SHA256_CTX *)ctx) == 1 ? TPP_UPDATES_OK : TPP_UPDATES_E_IO;
}

/** Verifies an Ed25519 signature with OpenSSL: 1 when it verifies, else 0. */
int32_t tpp_test_ed25519_verify(const uint8_t pub[32], const uint8_t *msg,
                                uint32_t msg_len, const uint8_t *sig, uint32_t sig_len) {
    int32_t ok = 0;
    EVP_PKEY *pkey;
    EVP_MD_CTX *md;
    if (sig_len != 64u) {
        return 0;
    }
    pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
    md = EVP_MD_CTX_new();
    if (pkey != NULL && md != NULL &&
        EVP_DigestVerifyInit(md, NULL, NULL, NULL, pkey) == 1) {
        ok = EVP_DigestVerify(md, sig, sig_len, msg, msg_len) == 1;
    }
    EVP_MD_CTX_free(md);
    EVP_PKEY_free(pkey);
    return ok;
}

/** Signs msg with the Ed25519 key of seed with OpenSSL: 0, or -1. */
int32_t tpp_test_ed25519_sign(const uint8_t seed[32], const uint8_t *msg,
                              uint32_t msg_len, uint8_t sig[64]) {
    int32_t rc = -1;
    size_t n = 64u;
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, seed, 32);
    EVP_MD_CTX *md = EVP_MD_CTX_new();
    if (pkey != NULL && md != NULL &&
        EVP_DigestSignInit(md, NULL, NULL, NULL, pkey) == 1 &&
        EVP_DigestSign(md, sig, &n, msg, msg_len) == 1 && n == 64u) {
        rc = 0;
    }
    EVP_MD_CTX_free(md);
    EVP_PKEY_free(pkey);
    return rc;
}

/** Signature verify: Ed25519 of msg under the test key key_id; Unsupported for any other
 * algorithm. */
static int32_t verify(void *user, uint32_t alg, uint32_t key_id, const uint8_t *msg,
                      uint32_t msg_len, const uint8_t *sig, uint32_t sig_len) {
    const tpp_test_keys *k = (const tpp_test_keys *)user;
    if (alg != TPP_UPDATES_SIG_ED25519) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    for (uint32_t i = 0u; i < k->n; i++) {
        if (k->id[i] != key_id || k->alg[i] != alg) {
            continue;
        }
        return tpp_test_ed25519_verify(k->pub[i], msg, msg_len, sig, sig_len)
                   ? TPP_UPDATES_OK
                   : TPP_UPDATES_E_BAD_SIGNATURE;
    }
    return TPP_UPDATES_E_UNKNOWN_KEY; /* no key for key_id, or none of this algorithm */
}

/** Constant-time compare: 1 when the len bytes are equal. */
static int32_t equal(void *user, const uint8_t *a, const uint8_t *b, uint32_t len) {
    (void)user;
    return CRYPTO_memcmp(a, b, len) == 0 ? 1 : 0;
}

/** Fills ops with SHA-256 and Ed25519 over OpenSSL, the keys looked up in keys. */
void tpp_test_crypto(tpp_updates_crypto_ops *ops, tpp_test_keys *keys) {
    memset(ops, 0, sizeof *ops);
    ops->struct_size = (uint32_t)sizeof *ops;
    ops->abi_version = TPP_UPDATES_ABI_VERSION;
    ops->user = keys;
    ops->sig_algs = 1u << TPP_UPDATES_SIG_ED25519;
    ops->sha256_ctx_size = ctx_size;
    ops->sha256_start = sha_start;
    ops->sha256_update = sha_update;
    ops->sha256_finish = sha_finish;
    ops->verify = verify;
    ops->equal = equal;
}
