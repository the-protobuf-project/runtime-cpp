// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/bytes.h bytes.h: hex and number parsing for the
 * linkvec text format, and hex formatting for failure messages. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_BYTES_H_
#define TPP_TESTS_VEC_BYTES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace linkvec {

/** The bytes of a vector: payloads, packets, frames. */
using Bytes = std::vector<std::uint8_t>;

/** Parses "-" (no bytes) or an even number of upper-case hex digits; false for any other
 * text. */
bool ParseBytes(const std::string& text, Bytes* out);

/** Parses a decimal number of at most 20 digits that fits in 64 bits; false for empty
 * text, a sign or any other character. */
bool ParseDec(const std::string& text, std::uint64_t* out);

/** Parses a decimal number that fits in 32 bits. */
bool ParseDec32(const std::string& text, std::uint32_t* out);

/** Parses exactly 8 upper-case hex digits as the u32 value (a nonce, a digest or a CRC),
 * not its wire bytes. */
bool ParseHex32(const std::string& text, std::uint32_t* out);

/** Upper-case hex of len bytes starting at data; "-" when len is 0 (data is not read
 * then). */
std::string ToHex(const std::uint8_t* data, std::size_t len);

/** Upper-case hex of the bytes; "-" when empty. */
std::string ToHex(const Bytes& bytes);

/** The u32 value as 8 upper-case hex digits. */
std::string Hex32(std::uint32_t value);

/** Expected against actual bytes for a failure message: both in hex when short, else
 * lengths and the first difference. */
std::string BytesMismatch(const Bytes& expected, const Bytes& actual);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_BYTES_H_
