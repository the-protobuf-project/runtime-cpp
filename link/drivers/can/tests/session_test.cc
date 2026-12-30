// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/session_test.cc Two links over the simulated CAN bus
 * (spec.md 4.8): a session opens, and a publish, a call and a long message cross it, as
 * classic frames and as CAN FD frames. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/can_rig.hpp"

namespace {

using can_test::Rig;

/// n bytes of a pattern that starts at seed.
std::vector<std::uint8_t> Bytes(std::size_t n, std::uint8_t seed) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(seed + i * 7);
  }
  return v;
}

/// Opens a session between two nodes with the given frame flags; both nodes are made in
/// the rig.
void RunSession(std::uint32_t flags, std::uint32_t unit, std::size_t big) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, flags, unit);
  auto& b = rig.Add(0x101, 0x100, flags, unit);
  ASSERT_EQ(a.rc, 0);
  ASSERT_EQ(b.rc, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000))
      << "the session did not open";
  const auto small = Bytes(30, 1), large = Bytes(big, 9);
  ASSERT_EQ(a.Publish(small, rig.now, true), 0);
  ASSERT_TRUE(
      rig.Until([&] { return !a.pub_status.empty() && !b.messages.empty(); }, 5000));
  EXPECT_EQ(a.pub_status[0], 0u);
  EXPECT_EQ(b.messages[0], small);
  ASSERT_EQ(b.Call(large, rig.now), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.call_status.empty(); }, 15000))
      << "the call did not end";
  EXPECT_EQ(b.call_status[0], 0u);
  EXPECT_EQ(b.answers[0], large);
  for (const auto* n : {&a, &b}) {
    EXPECT_EQ(n->ctr().bad_frame + n->ctr().seq + n->ctr().n_as + n->ctr().n_bs +
                  n->ctr().n_cr + n->ctr().n_ar + n->ctr().rx_full,
              0u);
  }
}

TEST(CanSession, ClassicPublishAndCall) {
  RunSession(0, 244, 600);
}
TEST(CanSession, ClassicExtendedIdentifiers) {
  RunSession(TPP_CAN_F_EXT, 100, 300);
}
TEST(CanSession, FdPublishAndCall) {
  RunSession(TPP_CAN_F_FD | TPP_CAN_F_BRS, 244, 600);
}
TEST(CanSession, FdLargeUnitUsesTheEscape) {
  RunSession(TPP_CAN_F_FD, 5000, 4500);
}

TEST(CanSession, ReceiverAnnouncesBlockSizeAndStmin) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0, 244);
  auto& b = rig.Add(0x101, 0x100, 0, 244, 4, 3);  // b receives with BS 4 and STmin 3 ms
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 8000));
  ASSERT_EQ(a.Publish(Bytes(200, 3), rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.messages.empty(); }, 8000));
  EXPECT_EQ(b.messages[0], Bytes(200, 3));
  EXPECT_EQ(a.ctr().n_bs + a.ctr().n_as, 0u);
}

TEST(CanSession, FixedAddressesOpenASession) {
  std::uint32_t atx = 0, arx = 0, btx = 0, brx = 0;
  ASSERT_EQ(tpp_link_can_fixed_ids(0x12, 0x34, 6, 3, &atx, &arx), 0);
  ASSERT_EQ(tpp_link_can_fixed_ids(0x34, 0x12, 3, 6, &btx, &brx), 0);
  EXPECT_EQ(atx, 0x18DA3412u);
  EXPECT_EQ(arx, 0x0CDA1234u);
  EXPECT_EQ(btx, arx);
  EXPECT_EQ(brx, atx);
  Rig rig;
  auto& a = rig.Add(atx, arx, TPP_CAN_F_EXT);
  auto& b = rig.Add(btx, brx, TPP_CAN_F_EXT);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  ASSERT_EQ(a.Publish(Bytes(40, 2), rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.messages.empty(); }, 5000));
  EXPECT_EQ(tpp_link_can_fixed_ids(5, 5, 0, 0, &atx, &arx), TPP_LINK_E_INVALID_ARGUMENT);
}

// A setting out of its range is refused at the start with INVALID_ARGUMENT and no
// transport comes up (spec.md 4.8, What a deployment configures).
TEST(CanSession, SettingsOutOfRangeAreRefused) {
  struct Case {
    std::uint32_t tx, rx, flags, unit, bs, stmin;
  };
  const Case cases[] = {
      {0x100, 0x100, 0, 244, 0, 0},                   // equal identifiers
      {0x800, 0x101, 0, 244, 0, 0},                   // an identifier above 11 bits
      {0x100, 0x20000000, TPP_CAN_F_EXT, 244, 0, 0},  // above 29 bits
      {0x100, 0x101, 0, 23, 0, 0},                    // a unit below 24
      {0x100, 0x101, 0, 65536, 0, 0},                 // a unit above 65535
      {0x100, 0x101, 0, 244, 256, 0},                 // BS above 255
      {0x100, 0x101, 0, 244, 0, 128},                 // STmin above 127
  };
  for (const Case& c : cases) {
    Rig rig;
    auto& a = rig.Add(c.tx, c.rx, c.flags, c.unit, c.bs, c.stmin);
    EXPECT_EQ(a.rc, TPP_LINK_E_INVALID_ARGUMENT)
        << "tx " << c.tx << " rx " << c.rx << " unit " << c.unit << " bs " << c.bs
        << " stmin " << c.stmin;
    rig.Run(100);
    EXPECT_FALSE(a.open());
  }
}

}  // namespace
