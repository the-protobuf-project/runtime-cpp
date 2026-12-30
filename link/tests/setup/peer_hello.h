// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/peer_hello.h The HELLO that the peer of the channel and setup
 * rig (rig.h) sends, built from the settings of a rig. @ingroup link_tests */
#ifndef TPP_TESTS_SETUP_PEER_HELLO_H_
#define TPP_TESTS_SETUP_PEER_HELLO_H_

#include <cstdint>

#include "link/tests/setup/rig_types.h"

namespace tpp_test {

/// The HELLO of the peer with the max_message, frag_window, capabilities and names_count
/// of rc; echo makes it the second HELLO (it echoes the nonce of this side).
inline Bytes PeerHello(const RigConfig& rc, bool echo) {
  Bytes b = Hex(echo ? "0111D4C3B2A144332211" : "0011D4C3B2A144332211");
  b[0] = echo ? 0x01 : 0x00;
  const Bytes t = {0xF4,
                   0x00,
                   static_cast<std::uint8_t>(rc.peer_max_message),
                   static_cast<std::uint8_t>(rc.peer_max_message >> 8),
                   rc.peer_frag_window,
                   rc.peer_caps,
                   static_cast<std::uint8_t>(rc.peer_names),
                   static_cast<std::uint8_t>(rc.peer_names >> 8)};
  b.insert(b.end(), t.begin(), t.end());
  return b;
}

}  // namespace tpp_test

#endif  // TPP_TESTS_SETUP_PEER_HELLO_H_
