// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/caps_test.cc The HELLO bit RELIABLE is "reliable AND ordered"
 * (spec.md section 3.4), and that bit of both sides decides the progress ACKs and the ack
 * timeout (sections 4.2 and 6.5); the CRC trailer depends on integrity and ordered only
 * (4.2). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hello;
using tpp_test::Rig;
using tpp_test::WithCrc;

constexpr std::uint32_t kB = TPP_LINK_T_BOUNDARIES;
constexpr std::uint32_t kI = TPP_LINK_T_INTEGRITY;
constexpr std::uint32_t kO = TPP_LINK_T_ORDERED;
constexpr std::uint32_t kR = TPP_LINK_T_RELIABLE;
constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;

// The transport facts of a link and what follows from them.
struct Facts {
  // The TPP_LINK_T_* facts.
  std::uint32_t flags;
  // Bit 0 of the capabilities byte of its HELLO.
  std::uint8_t caps;
  // True when the datagram carries the CRC trailer.
  bool crc;
  // ack_timeout in ms against a RELIABLE peer: 2000 when both sides are RELIABLE, else
  // 400 (progress ACKs in use).
  std::uint64_t ack_timeout;
};

/// A test over the facts of a transport (the parameter).
class Caps : public ::testing::TestWithParam<Facts> {};

TEST_P(Caps, BitTrailerAndAckTimeoutFollowTheFacts) {
  const Facts f = GetParam();
  Rig r(f.flags, 30);
  ASSERT_TRUE(r.ok());
  r.Up(kMine);
  const Bytes h = r.Take();
  ASSERT_EQ(h.size(), f.crc ? 22U : 18U)
      << "the CRC trailer is added when integrity or ordered is missing";
  EXPECT_EQ(h[15], f.caps);
  const Bytes peer = Hello(kPeer, kMine);  // a RELIABLE peer, echoing me: ESTABLISHED, my
                                           // SETUP is sent and waits for its ACK
  ASSERT_EQ(r.Rx(f.crc ? WithCrc(peer, 0, 0) : peer), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  while (!r.Take().empty()) {}
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1000U + f.ack_timeout);
}

// NOLINTNEXTLINE(misc-const-correctness): a variable inside the macro
INSTANTIATE_TEST_SUITE_P(
    Facts, Caps,
    ::testing::Values(Facts{kB | kI | kO | kR, 1, false, 2000},  // BLE: both RELIABLE
                      Facts{kB | kO | kR, 1, true,
                            2000},  // no integrity: CRC, still reliable and ordered
                      Facts{kB | kI | kR, 0, true,
                            400},                    // reliable, not ordered: no bit, CRC
                      Facts{kB | kR, 0, true, 400},  // reliable only
                      Facts{kB | kI | kO, 0, false, 400}));  // ordered, not reliable

}  // namespace
