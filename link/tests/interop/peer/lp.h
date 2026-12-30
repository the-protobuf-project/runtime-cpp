// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/lp.h The text helpers of "linkpeer 1" (docs/interop.md
 * in the link repository): words, numbers and hex, shared by the peer and the
 * orchestrator. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_LP_H_
#define TPP_HOST_INTEROP_LP_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tpp_interop {

/// The line a peer prints first: the name and the version of the protocol.
inline constexpr const char* kBanner = "linkpeer 1";

/// Splits a line at single spaces into words (no empty words); a trailing CR or LF is
/// dropped first.
inline std::vector<std::string> Split(const std::string& line) {
  std::vector<std::string> w;
  std::string cur;
  for (const char c : line) {
    if (c == ' ') {
      if (!cur.empty()) {
        w.push_back(cur);
      }
      cur.clear();
    } else if (c != '\r' && c != '\n') {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) {
    w.push_back(cur);
  }
  return w;
}

/// Splits a command line at single spaces into words, exactly: one space between two
/// words, so a double space, a leading or a trailing space gives an empty word; one CR
/// directly before the end of the line is dropped (CRLF), a CR anywhere else stays in its
/// word. An empty line has no words.
inline std::vector<std::string> SplitStrict(std::string line) {
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  std::vector<std::string> w;
  if (line.empty()) {
    return w;
  }
  std::size_t from = 0;
  for (std::size_t at; (at = line.find(' ', from)) != std::string::npos; from = at + 1U) {
    w.push_back(line.substr(from, at - from));
  }
  w.push_back(line.substr(from));
  return w;
}

/// Lowercase hex of n bytes; "-" when n is 0 (a line never holds an empty word).
inline std::string ToHex(const std::uint8_t* p, std::size_t n) {
  static const char kDigits[] = "0123456789abcdef";
  if (n == 0U) {
    return "-";
  }
  std::string s;
  s.reserve(2U * n);
  for (std::size_t i = 0; i < n; ++i) {
    s.push_back(kDigits[p[i] >> 4U]);
    s.push_back(kDigits[p[i] & 15U]);
  }
  return s;
}

/// Decodes hex of either case ("-" is no bytes) into out; false on an odd length or a
/// character that is not a hex digit.
inline bool FromHex(const std::string& s, std::vector<std::uint8_t>* out) {
  out->clear();
  if (s == "-") {
    return true;
  }
  if (s.empty() || s.size() % 2U != 0U) {
    return false;
  }
  for (std::size_t i = 0; i < s.size(); i += 2U) {
    unsigned v = 0;
    for (std::size_t k = 0; k < 2U; ++k) {
      const char c = s[i + k];
      unsigned d;
      if (c >= '0' && c <= '9') {
        d = static_cast<unsigned>(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        d = static_cast<unsigned>(c - 'a') + 10U;
      } else if (c >= 'A' && c <= 'F') {
        d = static_cast<unsigned>(c - 'A') + 10U;
      } else {
        return false;
      }
      v = v * 16U + d;
    }
    out->push_back(static_cast<std::uint8_t>(v));
  }
  return true;
}

/// Parses an unsigned decimal number (digits only, leading zeros allowed, at most
/// 2^64-1); false for anything else.
inline bool ParseU64(const std::string& s, std::uint64_t* v) {
  if (s.empty()) {
    return false;
  }
  std::uint64_t x = 0;
  for (const char c : s) {
    if (c < '0' || c > '9') {
      return false;
    }
    const std::uint64_t d = static_cast<std::uint64_t>(c - '0');
    if (x > (UINT64_MAX - d) / 10U) {
      return false;
    }
    x = x * 10U + d;
  }
  *v = x;
  return true;
}

/// Parses a decimal number with an optional minus sign that fits 32 bits; false for
/// anything else.
inline bool ParseI32(const std::string& s, std::int32_t* v) {
  const bool neg = !s.empty() && s[0] == '-';
  std::uint64_t u = 0;
  if (!ParseU64(neg ? s.substr(1) : s, &u) || u > (neg ? 2147483648ULL : 2147483647ULL)) {
    return false;
  }
  *v = neg ? static_cast<std::int32_t>(-static_cast<std::int64_t>(u))
           : static_cast<std::int32_t>(u);
  return true;
}

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_LP_H_
