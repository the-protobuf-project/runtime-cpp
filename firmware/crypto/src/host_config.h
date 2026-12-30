// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/src/host_config.h
 * What a computer builds of Mbed TLS 4 (tf-psa-crypto): only what psa.c asks for. As
 * ESP-IDF does, the library may assume that nobody else writes the buffers of a call (so
 * in-place use is tested as the device runs it), and takes random numbers from outside.
 * @ingroup fw_crypto */
#ifndef TPP_FIRMWARE_CRYPTO_HOST_CONFIG_H_
#define TPP_FIRMWARE_CRYPTO_HOST_CONFIG_H_

/** The AEAD. */
#define PSA_WANT_ALG_CHACHA20_POLY1305 1
/** The key agreement. */
#define PSA_WANT_ALG_ECDH 1
/** The MAC of the HKDF. */
#define PSA_WANT_ALG_HMAC 1
/** The hash. */
#define PSA_WANT_ALG_SHA_256 1
/** Curve25519. */
#define PSA_WANT_ECC_MONTGOMERY_255 1
/** Keys of the AEAD. */
#define PSA_WANT_KEY_TYPE_CHACHA20 1
/** Keys of the MAC. */
#define PSA_WANT_KEY_TYPE_HMAC 1
/** Public values. */
#define PSA_WANT_KEY_TYPE_ECC_PUBLIC_KEY 1
/** Private keys. */
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_BASIC 1
/** Private keys that come from random.h. */
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_IMPORT 1
/** The import writes them in the standard form. */
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_EXPORT 1
/** The PSA API itself. */
#define MBEDTLS_PSA_CRYPTO_C
/** random_host.c gives the random numbers. */
#define MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG
/** As in ESP-IDF: no copies of the buffers. */
#define MBEDTLS_PSA_ASSUME_EXCLUSIVE_BUFFERS
/** Needed by MBEDTLS_PLATFORM_MEMORY. */
#define MBEDTLS_PLATFORM_C
/** A test counts what the library takes from the heap. */
#define MBEDTLS_PLATFORM_MEMORY

#endif /* TPP_FIRMWARE_CRYPTO_HOST_CONFIG_H_ */
