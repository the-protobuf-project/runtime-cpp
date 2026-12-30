// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/frame/crc32.c
 * CRC-32/ISO-HDLC (spec.md section 4.3), bitwise: no table, so no flash for one. Eight
 * shift steps per byte; speed is traded for size on purpose.
 * @ingroup link_frame */
#include "tpp/link/frame/crc32.h"

#include <stddef.h>

/** The reflected polynomial 0x04C11DB7. */
#define TPP_LINK_CRC32_POLY 0xEDB88320u

/** Runs len bytes through the shift register c (already inverted). @param c the register
 * @param data the bytes @param len the bytes at data @return the register after them */
static uint32_t crc_run(uint32_t c, const uint8_t *data, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        c ^= data[i];
        for (uint32_t k = 0; k < 8u; k++) {
            c = (c >> 1) ^ (TPP_LINK_CRC32_POLY & (0u - (c & 1u)));
        }
    }
    return c;
}

int32_t tpp_link_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len,
                              uint32_t *out) {
    if (out == NULL || (data == NULL && len != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *out = ~crc_run(~crc, data, len);
    return TPP_LINK_OK;
}

int32_t tpp_link_crc32_packet(uint32_t first_nonce, uint32_t second_nonce,
                              const uint8_t *packet, uint32_t len, uint32_t *out) {
    uint8_t prefix[8];
    uint32_t c;
    if (out == NULL || (packet == NULL && len != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < 4u; i++) {
        prefix[i] = (uint8_t)(first_nonce >> (8u * i));
        prefix[4u + i] = (uint8_t)(second_nonce >> (8u * i));
    }
    c = crc_run(0xFFFFFFFFu, prefix, 8u);
    *out = ~crc_run(c, packet, len);
    return TPP_LINK_OK;
}
