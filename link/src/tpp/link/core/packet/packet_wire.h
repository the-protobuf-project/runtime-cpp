// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/packet/packet_wire.h
 * Internal to the packet module (packet.c, packet_parse.c, packet_put.c): the constants and byte readers they share.
 * Other modules include packet.h only.
 * @ingroup link_packet */
#ifndef TPP_LINK_CORE_PACKET_WIRE_H_
#define TPP_LINK_CORE_PACKET_WIRE_H_

#include <stdint.h>

#include "tpp/link/core/packet/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Sizes and ranges of the wire format (spec.md sections 3, 3.2 and 7.1). */
enum {
    TPP_LINK_WIRE_FIXED = 3,           /**< control, channel and kind (or status), seq: DATA and ACK */
    TPP_LINK_WIRE_HELLO = 18,          /**< a v1 HELLO */
    TPP_LINK_WIRE_MAX_OFFSET = 65534,  /**< fragment offset and progress ACK offset */
    TPP_LINK_WIRE_MAX_ID = 16383       /**< message id: a varint of 1..2 bytes */
};

/** Results of tpp_link_wire_varint: read, cut off by the end of the input, or malformed (not minimal, too long). */
enum {
    TPP_LINK_VG_OK = 0,                /**< read */
    TPP_LINK_VG_CUT = 1,               /**< cut off by the end of the input */
    TPP_LINK_VG_BAD = 2                /**< malformed: not minimal, too long or above 32 bits */
};

/** Reads a varint of at most max (1..5) bytes at in; *value and *used are set only on TPP_LINK_VG_OK. A fifth byte above 0F is BAD. @param in the input bytes @param len the bytes at in @param max the longest varint allowed @param value receives the value @param used receives the byte count @return TPP_LINK_VG_OK, TPP_LINK_VG_CUT or TPP_LINK_VG_BAD */
int tpp_link_wire_varint(const uint8_t *in, uint32_t len, uint32_t max, uint32_t *value, uint32_t *used);

/** Nonzero when a HELLO field of p is outside its range (spec.md section 3.4); the parser and the builder both use it. @param p the HELLO fields @return nonzero when a field is out of range, else 0 */
int tpp_link_wire_hello_bad(const tpp_link_pkt *p);

/** The u16 at b, little-endian; two bytes must be readable. @param b the bytes @return the value */
static inline uint32_t tpp_link_wire_r16(const uint8_t *b) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8);
}

/** The u32 at b, little-endian; four bytes must be readable. @param b the bytes @return the value */
static inline uint32_t tpp_link_wire_r32(const uint8_t *b) {
    return tpp_link_wire_r16(b) | (tpp_link_wire_r16(&b[2]) << 16);
}

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_PACKET_WIRE_H_ */
