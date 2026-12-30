// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/frame/crc32.h
 * CRC-32/ISO-HDLC (spec.md section 4.3): poly 0x04C11DB7 reflected, init and xorout
 * 0xFFFFFFFF. Linked only by stream and unordered bindings. Bitwise, no table. Functions
 * return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for a NULL out or NULL data with len
 * above 0.
 * @ingroup link_frame */
#ifndef TPP_LINK_FRAME_CRC32_H_
#define TPP_LINK_FRAME_CRC32_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The check value: the CRC of the nine ASCII bytes 31..39 (spec.md section 4.3). */
#define TPP_LINK_CRC32_CHECK 0xCBF43926u

/**
 * Continues a CRC over data in the style of zlib crc32(): start with crc = 0, pass each
 * result back in; *out is the finished CRC of everything given so far. data may be NULL
 * when len is 0.
 * @param crc the CRC so far, 0 to start @param data the bytes @param len the bytes at
 * data @param out receives the CRC @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT
 */
int32_t tpp_link_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len,
                              uint32_t *out);

/**
 * The CRC of one packet with its 8-byte prefix (spec.md section 4.3): first_nonce then
 * second_nonce as u32 little-endian, then the packet. DATA and ACK: the sender's nonce
 * first. HELLO: both nonces 0. *out is the value sent as u32 little-endian trailer.
 * @param first_nonce the first nonce of the prefix @param second_nonce the second nonce
 * @param packet the packet @param len the bytes at packet @param out receives the CRC
 * @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT
 */
int32_t tpp_link_crc32_packet(uint32_t first_nonce, uint32_t second_nonce,
                              const uint8_t *packet, uint32_t len, uint32_t *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_FRAME_CRC32_H_ */
