// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/src/random_esp32s3.c
 * The random bytes of the ESP32-S3: esp_fill_random, and only while something feeds it.
 * ESP-IDF fills the buffer without a word when nothing does, and such bytes are not fit
 * for a key. Link's board code knows whether a source is on (the ADC source that boot()
 * starts, or the Bluetooth controller; board.h): tpp_board_nonce answers 0 when it sees
 * none. So it is asked before the bytes are taken and again after, and a "no" of either
 * is a refusal. What it cannot see is in board.h of Link.
 * @ingroup fw_crypto */
#include "random.h"

#if defined(TPP_LINK_SECURITY) && TPP_LINK_SECURITY

#include <string.h>

#include "board.h" /* tpp_board_nonce: Link's board code (component tpp_link) */
#include "esp_random.h"
#include "psa/crypto.h"

int32_t tpp_fw_random(uint8_t *out, size_t len) {
    if (tpp_board_nonce(NULL) != 0u) {
        esp_fill_random(out, len);
        if (tpp_board_nonce(NULL) != 0u) {
            return 0;
        }
    }
    memset(out, 0, len);
    return -1;
}

#else
/** An empty file is not C. */
typedef int tpp_fw_random_not_built;
#endif
