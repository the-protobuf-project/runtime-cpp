// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/include/tpp/firmware/crypto/crypto.h
 * The cryptography that Link's own protection needs (tpp/link/security.h), from the
 * library of the platform: Mbed TLS through PSA Crypto, on the ESP32-S3 the one that
 * ESP-IDF ships. Only in a build with TPP_LINK_SECURITY=1; without it a program that asks
 * for it does not link, so nothing runs unprotected by accident.
 * @ingroup fw_crypto */
#ifndef TPP_FIRMWARE_CRYPTO_H_
#define TPP_FIRMWARE_CRYPTO_H_

#include "tpp/link/security.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * The crypto interface for Link: always the same struct, which lives for ever. NULL when
 the library could not start; Link then refuses to build the link.
 * Its keypair refuses while nothing feeds the random generator of the chip, so a
 handshake fails instead of using a key that could be guessed.
 @return the crypto interface, or NULL when the library could not start */
const tpp_link_crypto *tpp_fw_crypto(void);

/** The key of this device, 32 bytes. The build makes this variable from the project's
 * file link-key.local (firmware/crypto/encryption.cmake). */
extern const uint8_t tpp_fw_link_key[TPP_LINK_KEY_BYTES];

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_CRYPTO_H_ */
