// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/provider/tpp_mbedtls_config.h
 * The Mbed TLS configuration of the host test provider: SHA-256, HMAC (md),
 * ChaCha20-Poly1305 and the platform helpers, nothing else. X25519 is the Everest scalar
 * multiplication, called directly (it needs no bignum). Test only.
 * @ingroup link_tests */
#ifndef TPP_TEST_MBEDTLS_CONFIG_H_
#define TPP_TEST_MBEDTLS_CONFIG_H_

/** Platform helpers (mbedtls_platform_zeroize). */
#define MBEDTLS_PLATFORM_C
/** SHA-256. */
#define MBEDTLS_SHA256_C
/** The message digest layer, for HMAC. */
#define MBEDTLS_MD_C
/** ChaCha20. */
#define MBEDTLS_CHACHA20_C
/** Poly1305. */
#define MBEDTLS_POLY1305_C
/** ChaCha20-Poly1305 (RFC 8439). */
#define MBEDTLS_CHACHAPOLY_C
/** Compiles the Everest X25519 (Hacl_Curve25519_crypto_scalarmult); the bignum and EC
 * code of Mbed TLS is not used. */
#define MBEDTLS_ECDH_VARIANT_EVEREST_ENABLED

#endif /* TPP_TEST_MBEDTLS_CONFIG_H_ */
