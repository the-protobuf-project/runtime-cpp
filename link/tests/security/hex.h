// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/hex.h
 * Hex strings for the security tests: a byte vector from hex text (spaces and newlines
 * ignored) and the other way.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_HEX_H_
#define TPP_LINK_TESTS_SECURITY_HEX_H_

#include <cstdint>
#include <string>
#include <vector>

namespace tpp_sec {

/** The bytes of a hex string; a character that is not a hex digit and not a space is
 * skipped. */
inline std::vector<uint8_t> hex(const std::string& text) {
  std::vector<uint8_t> out;
  int half = -1;
  for (const char ch : text) {
    const int v = (ch >= '0' && ch <= '9')   ? ch - '0'
                  : (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10
                  : (ch >= 'A' && ch <= 'F') ? ch - 'A' + 10
                                             : -1;
    if (v < 0) {
      continue;
    }
    if (half < 0) {
      half = v;
    } else {
      out.push_back(static_cast<uint8_t>(half * 16 + v));
      half = -1;
    }
  }
  return out;
}

/** The lower-case hex text of bytes. */
inline std::string str(const uint8_t* p, size_t n) {
  static const char d[] = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; i++) {
    s += d[p[i] >> 4];
    s += d[p[i] & 15];
  }
  return s;
}

/** The lower-case hex text of a byte vector. */
inline std::string str(const std::vector<uint8_t>& v) {
  return str(v.data(), v.size());
}

}  // namespace tpp_sec

#endif /* TPP_LINK_TESTS_SECURITY_HEX_H_ */
