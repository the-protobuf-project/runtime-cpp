// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/provider/provider.h
 * The host test provider of the crypto interface (tpp/link/security.h): Mbed TLS 3.6 for
 * SHA-256, HMAC-SHA-256 and ChaCha20-Poly1305, the Everest X25519 of Mbed TLS for the key
 * agreement, and the operating system's /dev/urandom for the private keys. It exists to
 * test Link on a computer; it is not a product provider and a device links its own
 * library through its own struct (see docs/security.md section 3).
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_PROVIDER_H_
#define TPP_LINK_TESTS_SECURITY_PROVIDER_H_

#include <stdint.h>

#include "tpp/link/security.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The crypto interface of the provider; static, always the same struct. */
const tpp_link_crypto *tpp_test_crypto(void);

/** X25519(priv, 9): the public value of a private key (RFC 7748), for a test that fixes
 * the private keys. */
int32_t tpp_test_x25519_public(const uint8_t priv[32], uint8_t pub[32]);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_TESTS_SECURITY_PROVIDER_H_ */
