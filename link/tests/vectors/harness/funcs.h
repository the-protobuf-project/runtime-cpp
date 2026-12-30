// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/funcs.h funcs.h: the function cases (no link): crc,
 * cobs_encode and cobs_decode, run against a table of the frame functions.
 * @ingroup link_tests */
#ifndef TPP_TESTS_VEC_FUNCS_H_
#define TPP_TESTS_VEC_FUNCS_H_

#include <cstdint>
#include <string>

#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/** The frame functions of tpp/link/frame/crc32.h and cobs.h, as a table: the real ones
 * (frame_real.h) or a test's own. */
struct FrameApi {
  /** tpp_link_crc32_update: continue a CRC, zlib style (start with 0). */
  std::int32_t (*crc32_update)(std::uint32_t crc, const std::uint8_t* data,
                               std::uint32_t len, std::uint32_t* out);
  /** tpp_link_crc32_packet: the CRC of a packet with its 8-byte nonce prefix. */
  std::int32_t (*crc32_packet)(std::uint32_t first, std::uint32_t second,
                               const std::uint8_t* packet, std::uint32_t len,
                               std::uint32_t* out);
  /** tpp_link_cobs_encode: canonical COBS without the delimiter. */
  std::int32_t (*cobs_encode)(const std::uint8_t* in, std::uint32_t len,
                              std::uint8_t* out, std::uint32_t cap,
                              std::uint32_t* out_len);
  /** tpp_link_cobs_decode: decode one frame; INVALID_ARGUMENT for a bad frame. */
  std::int32_t (*cobs_decode)(const std::uint8_t* in, std::uint32_t len,
                              std::uint8_t* out, std::uint32_t cap,
                              std::uint32_t* out_len);
};

/** Runs the single step of a function case against api. True when it passed; else *error
 * says what differed. */
bool RunFunction(const FrameApi& api, const Step& step, std::string* error);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_FUNCS_H_
