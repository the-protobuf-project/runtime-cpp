// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/src/random.h
 * Where the private keys of Link's protection come from: one function that each platform
 * gives (random_esp32s3.c, random_host.c). Private to crypto/.
 * @ingroup fw_crypto */
#ifndef TPP_FIRMWARE_CRYPTO_RANDOM_H_
#define TPP_FIRMWARE_CRYPTO_RANDOM_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Fills out with len random bytes fit for a key and returns 0; or returns -1 when no
 * such source is there now, and then nothing in out may be used.
 * @param out where the bytes go @param len how many @return 0 or -1 */
int32_t tpp_fw_random(uint8_t *out, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_CRYPTO_RANDOM_H_ */
