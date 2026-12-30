// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/hex.h The byte string of the calls rig (rig.h) and its hex
 * form, as the vectors write units and payloads. @ingroup link_tests */
#ifndef TPP_TESTS_CALLS_HEX_H_
#define TPP_TESTS_CALLS_HEX_H_

#include <cstdint>
#include <string>
#include <vector>

namespace tpp_test {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// The bytes of a hex string (two digits a byte).
inline Bytes FromHex(const std::string& hex) {
  Bytes b;
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    b.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
  }
  return b;
}

/// The n bytes at p as upper-case hex.
inline std::string ToHex(const std::uint8_t* p, std::uint32_t n) {
  std::string s;
  for (std::uint32_t i = 0; i < n; ++i) {
    s += "0123456789ABCDEF"[p[i] >> 4], s += "0123456789ABCDEF"[p[i] & 15];
  }
  return s;
}

}  // namespace tpp_test

#endif  // TPP_TESTS_CALLS_HEX_H_
