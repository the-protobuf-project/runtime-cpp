// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/rig_types.h What the rig of the channel and setup tests is made
 * of: the transport flags, the settings of a rig, and the records of events and results.
 * @ingroup link_tests */
#ifndef TPP_TESTS_SETUP_RIG_TYPES_H_
#define TPP_TESTS_SETUP_RIG_TYPES_H_

#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "tpp/link.h"

namespace tpp_test {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// Transport facts of a BLE GATT binding: whole units, integrity, ordered, reliable.
constexpr std::uint32_t kBleFlags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                                    TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
// The same binding without RELIABLE: the progress-ACK mode of section 6.4 (integrity and
// order keep the CRC trailer away).
/// The same binding without RELIABLE.
constexpr std::uint32_t kLossy =
    TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED;

/// Bytes of a hex string.
inline Bytes Hex(const std::string& s) {
  Bytes b;
  for (std::size_t i = 0; i + 1 < s.size(); i += 2) {
    b.push_back(static_cast<std::uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
  }
  return b;
}

/// One event the application was told of.
struct Seen {
  /// The TPP_LINK_EV_* code.
  std::uint32_t code;
  /// The argument of the event.
  std::int32_t arg;
};

/// One result handed to an on_result.
struct Result {
  /// The call id (0 for a publish or a ping).
  std::uint32_t call_id;
  /// The status of the result.
  std::uint32_t status;
};

// The settings of a rig: what a test changes before the link exists.
/// The settings of a rig: what a test changes before the link exists.
struct RigConfig {
  /// The transport flags.
  std::uint32_t flags = kBleFlags;
  /// The unit size.
  std::uint32_t mtu = 20;
  /// Own frag_window (0 = default 8).
  std::uint32_t frag_window = 0;
  /// Own reassembly timeout (0 = default).
  std::uint32_t reassembly_ms = 0;
  /// Own setup_timeout (0 = default).
  std::uint32_t setup_timeout_ms = 0;
  /// Own number of reassembly slots (0 = default).
  std::uint32_t rx_slots = 0;
  /// Own name table size (up to 3 entries of the vectors).
  std::uint32_t names = 3;
  /// Own schema digest.
  std::uint32_t schema = 0xBCA9AFE5U;
  /// Own codec list.
  std::vector<std::uint8_t> codecs = {TPP_LINK_CODEC_PROTOBUF};
  // The HELLO the peer sends: its flags in byte 0 are fixed; these fill max_message,
  // frag_window, reliable bit and names.
  /// The max_message in the peer's HELLO.
  std::uint16_t peer_max_message = 256;
  /// The frag_window in the peer's HELLO.
  std::uint8_t peer_frag_window = 4;
  /// The capabilities in the peer's HELLO.
  std::uint8_t peer_caps = 1;
  /// The names_count in the peer's HELLO.
  std::uint16_t peer_names = 3;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_SETUP_RIG_TYPES_H_
