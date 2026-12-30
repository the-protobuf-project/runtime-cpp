// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/codec.c
 * TEST ONLY: the datagram of the UDP CAN port (udp.h): a frame to bytes and bytes to a
 * frame, with the rules that a receiver drops what is not a frame.
 * @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/can/udp/udp.h"

/** True when n is a data length of the format: 0..8, and with FD also 12 16 20 24 32
 * 48 64. @param n the data length @param fd non-zero for CAN FD @return 1 or 0 */
static int length_ok(uint32_t n, int fd) {
    if (n <= 8u) {
        return 1;
    }
    return fd && (n == 12u || n == 16u || n == 20u || n == 24u || n == 32u || n == 48u ||
                  n == 64u);
}

/** True when the flags and identifier of a frame are those of a frame of its format.
 * @param id the identifier @param flags the TPP_CAN_F_* flags @return 1 or 0 */
static int header_ok(uint32_t id, uint32_t flags) {
    if ((flags & ~7u) != 0u) {
        return 0;
    }
    if ((flags & TPP_CAN_F_BRS) != 0u && (flags & TPP_CAN_F_FD) == 0u) {
        return 0;
    }
    return id <= ((flags & TPP_CAN_F_EXT) != 0u ? 0x1FFFFFFFu : 0x7FFu);
}

uint32_t tpp_can_udp_encode(const tpp_can_frame *f, uint8_t *out) {
    if (f == NULL || out == NULL || !header_ok(f->id, f->flags) ||
        !length_ok(f->len, (f->flags & TPP_CAN_F_FD) != 0u)) {
        return 0u;
    }
    out[0] = (uint8_t)(f->id >> 24);
    out[1] = (uint8_t)(f->id >> 16);
    out[2] = (uint8_t)(f->id >> 8);
    out[3] = (uint8_t)f->id;
    out[4] = f->flags;
    out[5] = f->len;
    memcpy(out + 6, f->data, f->len);
    return 6u + f->len;
}

int32_t tpp_can_udp_decode(const uint8_t *b, uint32_t n, tpp_can_frame *f) {
    uint32_t id;
    if (b == NULL || f == NULL || n < 6u || n != 6u + b[5]) {
        return 0;
    }
    id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    if (!header_ok(id, b[4]) || !length_ok(b[5], (b[4] & TPP_CAN_F_FD) != 0u)) {
        return 0;
    }
    memset(f, 0, sizeof *f);
    f->id = id;
    f->flags = b[4];
    f->len = b[5];
    memcpy(f->data, b + 6, f->len);
    return 1;
}
