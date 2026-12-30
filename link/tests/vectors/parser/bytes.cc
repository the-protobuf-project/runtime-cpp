// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/bytes.cc bytes.cc: hex and number parsing and
 * formatting. Every access is checked against the text or the buffer length.
 * @ingroup link_tests */
#include "link/tests/vectors/parser/bytes.h"

#include <algorithm>

namespace linkvec {
namespace {

// The value of one upper-case hex digit, or -1.
int HexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

constexpr std::size_t kShortBytes =
    48;  // up to this many bytes a mismatch prints both sides whole

}  // namespace

/// Parses "-" (no bytes) or an even number of upper-case hex digits; false for any other
/// text.
bool ParseBytes(const std::string& text, Bytes* out) {
  out->clear();
  if (text == "-") {
    return true;
  }
  if (text.empty() || text.size() % 2 != 0) {
    return false;
  }
  for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
    const int hi = HexValue(text[i]);
    const int lo = HexValue(text[i + 1]);
    if (hi < 0 || lo < 0) {
      out->clear();
      return false;
    }
    out->push_back(static_cast<std::uint8_t>(hi * 16 + lo));
  }
  return true;
}

/// Parses a decimal number of at most 20 digits that fits in 64 bits; false for empty
/// text, a sign or any other character.
bool ParseDec(const std::string& text, std::uint64_t* out) {
  if (text.empty() || text.size() > 20) {
    return false;
  }
  std::uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
    if (value > (UINT64_MAX - digit) / 10) {
      return false;
    }
    value = value * 10 + digit;
  }
  *out = value;
  return true;
}

/// Parses a decimal number that fits in 32 bits.
bool ParseDec32(const std::string& text, std::uint32_t* out) {
  std::uint64_t value = 0;
  if (!ParseDec(text, &value) || value > UINT32_MAX) {
    return false;
  }
  *out = static_cast<std::uint32_t>(value);
  return true;
}

/// Parses exactly 8 upper-case hex digits as the u32 value.
bool ParseHex32(const std::string& text, std::uint32_t* out) {
  if (text.size() != 8) {
    return false;
  }
  std::uint32_t value = 0;
  for (const char c : text) {
    const int digit = HexValue(c);
    if (digit < 0) {
      return false;
    }
    value = (value << 4) | static_cast<std::uint32_t>(digit);
  }
  *out = value;
  return true;
}

/// Upper-case hex of len bytes starting at data; "-" when there are none.
std::string ToHex(const std::uint8_t* data, std::size_t len) {
  static const char kDigits[] = "0123456789ABCDEF";
  if (len == 0 || data == nullptr) {
    return "-";
  }
  std::string s;
  s.reserve(len * 2);
  for (std::size_t i = 0; i < len; ++i) {
    s.push_back(kDigits[data[i] >> 4]);
    s.push_back(kDigits[data[i] & 0x0F]);
  }
  return s;
}

/// Upper-case hex of bytes; "-" when it is empty.
std::string ToHex(const Bytes& bytes) {
  return ToHex(bytes.data(), bytes.size());
}

/// The 8 upper-case hex digits of value, most significant first.
std::string Hex32(std::uint32_t value) {
  const std::uint8_t b[4] = {
      static_cast<std::uint8_t>(value >> 24), static_cast<std::uint8_t>(value >> 16),
      static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)};
  return ToHex(b, 4);
}

/// Expected against actual bytes for a failure message: both in hex when short, else
/// lengths and the first difference.
std::string BytesMismatch(const Bytes& expected, const Bytes& actual) {
  if (expected.size() <= kShortBytes && actual.size() <= kShortBytes) {
    return "expected " + ToHex(expected) + ", actual " + ToHex(actual);
  }
  std::size_t at = 0;
  const std::size_t common = std::min(expected.size(), actual.size());
  while (at < common && expected[at] == actual[at]) {
    ++at;
  }
  const std::string s = "expected " + std::to_string(expected.size()) +
                        " bytes, actual " + std::to_string(actual.size()) + " bytes";
  if (at == common && expected.size() == actual.size()) {
    return s + ", no difference";
  }
  const std::size_t from = at < 8 ? 0 : at - 8;
  const auto slice = [from](const Bytes& b) {
    const std::size_t to = std::min(b.size(), from + 24);
    return from < to ? ToHex(b.data() + from, to - from) : std::string("-");
  };
  return s + ", first difference at offset " + std::to_string(at) + "; from offset " +
         std::to_string(from) + ": expected " + slice(expected) + ", actual " +
         slice(actual);
}

}  // namespace linkvec
