// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/include/tpp/updates/crypto.h
 * The digest and the signature check of the updates capability, through the application's
 * crypto (docs/updates/platform-app.md section 2). The core writes no cryptography and
 * holds no key: a key belongs to the application, which gives the key_id of the manifest
 * a meaning. Link's own interface (tpp_link_crypto) has a one-shot SHA-256 and no
 * signature, and a 1 MiB image cannot be hashed in one call, so this table is the
 * capability's own.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_CRYPTO_H_
#define TPP_UPDATES_CRYPTO_H_

#include <stdint.h>

#include "tpp/updates/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Algorithm number: Ed25519 (RFC 8032), the test algorithm. As sig_alg of the manifest.
 */
#define TPP_UPDATES_SIG_ED25519 1u
/** Algorithm number: ECDSA P-256 with SHA-256, signature as r then s, 32 bytes each, big
 * endian. As sig_alg of the manifest. */
#define TPP_UPDATES_SIG_ECDSA_P256 2u
/** Algorithm number: SHA-256, the only digest of layout 1. As digest_alg of the manifest.
 */
#define TPP_UPDATES_DIGEST_SHA256 1u
/** The most bytes of the context of the incremental SHA-256 that the core keeps. */
#define TPP_UPDATES_SHA256_CTX_MAX 256u

/** The crypto the core uses. Every member is required. */
typedef struct tpp_updates_crypto_ops {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    /// passed to every function
    void *user;
    /// bit n set: signature algorithm n (TPP_UPDATES_SIG_*) is available here; the core
    /// refuses a manifest of another with UNSUPPORTED_ALG before it checks anything else
    /// of the signature
    uint32_t sig_algs;
    uint32_t reserved; /**< zero */
    /** Bytes of the context of the incremental SHA-256 (at most
     * TPP_UPDATES_SHA256_CTX_MAX); the core keeps one in its own memory. */
    uint32_t (*sha256_ctx_size)(void *user);
    /** Starts a hash in ctx. OK or a negative result. */
    int32_t (*sha256_start)(void *user, void *ctx);
    /** Adds len bytes to the hash in ctx. May be called for 1 KiB at a time for 1 MiB. */
    int32_t (*sha256_update)(void *user, void *ctx, const uint8_t *data, uint32_t len);
    /** Ends the hash and writes the 32 bytes to out. */
    int32_t (*sha256_finish)(void *user, void *ctx, uint8_t out[32]);
    /** Verifies sig over msg with the public key of key_id for the algorithm alg. OK,
     * BAD_SIGNATURE, UNKNOWN_KEY (no key for key_id, or the key is not one of alg, so
     * that the unsigned key_id cannot move a key to another algorithm) or UNSUPPORTED (no
     * such algorithm here). A length of sig that the algorithm does not take is
     * BAD_SIGNATURE. */
    int32_t (*verify)(void *user, uint32_t alg, uint32_t key_id, const uint8_t *msg,
                      uint32_t msg_len, const uint8_t *sig, uint32_t sig_len);
    /** Constant-time comparison of len bytes: 1 when equal, 0 when not, negative for a
     * failure of the library. Used for the digests. */
    int32_t (*equal)(void *user, const uint8_t *a, const uint8_t *b, uint32_t len);
} tpp_updates_crypto_ops;

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_CRYPTO_H_ */
