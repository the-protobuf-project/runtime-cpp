// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/handover_test.cc The hand-over H of spec.md 4.8
 * (Receiver): H complete units wait for Link, 1 by default; a unit that is complete when
 * H wait is dropped (CAN_RX_FULL), and a first frame that finds H waiting is answered FC
 * OVFLW (CAN_RX_FULL at the receiver, CAN_FC_ABORT at the sender). H is 1 to 64 and
 * checked at the start. On the simulated bus, in virtual time. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/can_rawbus.hpp"
#include "link/drivers/can/tests/can_rig.hpp"

namespace {

using can_test::Raw;
using can_test::RawBus;

/// A unit of n bytes, each byte the number seed.
std::vector<std::uint8_t> Unit(std::size_t n, std::uint8_t seed) {
  return std::vector<std::uint8_t>(n, seed);
}

/// Two raw nodes on a bus: a sends, b is the receiver with the hand-over h and no Link
/// that takes its units.
struct Pair {
  explicit Pair(std::uint32_t h) : b(0x101, 0x100, 0, 244, 0, 0, h) {
    EXPECT_EQ(rig.Add(&a, 0), 0);
    EXPECT_EQ(rig.Add(&b, 1), 0);
    rig.Run(5);
  }
  /// Offers a unit at a and lets the bus run 3 ms (an SF) or 60 ms (the frames of a
  /// longer unit and the FC).
  void Send(std::size_t n, std::uint8_t seed) {
    ASSERT_EQ(a.Offer(Unit(n, seed)), 0);
    rig.Run(n <= 7 ? 3 : 60);
  }
  /// The units b has, oldest first.
  std::vector<std::vector<std::uint8_t>> Held() {
    std::vector<std::vector<std::uint8_t>> v;
    std::vector<std::uint8_t> u;
    while (b.Take(&u)) {
      v.push_back(u);
    }
    return v;
  }
  RawBus rig;
  Raw a{0x100, 0x101}, b;
};

// The default is 1: a second SF while one waits is dropped, a first frame is answered
// OVFLW, and when Link has taken the unit the next one is received.
TEST(CanHandOver, DefaultIsOne) {
  Pair p(0);
  p.Send(5, 1);
  p.Send(5, 2);  // an SF that finds the unit waiting
  EXPECT_EQ(p.b.ctr().rx_full, 1u);
  p.Send(30, 3);  // an FF that finds it waiting
  EXPECT_EQ(p.b.ctr().rx_full, 2u);
  EXPECT_EQ(p.a.ctr().fc_abort, 1u);
  EXPECT_TRUE(p.a.Idle());
  const auto held = p.Held();
  ASSERT_EQ(held.size(), 1u);
  EXPECT_EQ(held[0], Unit(5, 1));
  p.Send(30, 4);
  const auto next = p.Held();
  ASSERT_EQ(next.size(), 1u);
  EXPECT_EQ(next[0], Unit(30, 4));
  EXPECT_EQ(p.b.ctr().rx_full, 2u);
  EXPECT_EQ(p.a.ctr().fc_abort, 1u);
}

// H of 2, 3 and 64 hold that many units, in order, whatever their length (an SF, an FF
// with CFs); then the next SF is dropped, and the first frame beyond them is answered FC
// OVFLW. The buffer of the caller is not written beyond TPP_LINK_CAN_BUFFER_H.
TEST(CanHandOver, HoldsHUnitsAndRefusesTheNext) {
  for (std::uint32_t h : {2u, 3u, 64u}) {
    Pair p(h);
    for (std::uint32_t i = 0; i < h; i++) {
      p.Send(i % 2 == 0 ? 5 : 30, static_cast<std::uint8_t>(i));
    }
    EXPECT_EQ(p.b.ctr().rx_full, 0u) << "H " << h;
    p.Send(5, 100);  // an SF with H waiting
    EXPECT_EQ(p.b.ctr().rx_full, 1u) << "H " << h;
    p.Send(30, 101);  // an FF with H waiting
    EXPECT_EQ(p.b.ctr().rx_full, 2u) << "H " << h;
    EXPECT_EQ(p.a.ctr().fc_abort, 1u) << "H " << h;
    const auto held = p.Held();
    ASSERT_EQ(held.size(), h) << "H " << h;
    for (std::uint32_t i = 0; i < h; i++) {
      EXPECT_EQ(held[i], Unit(i % 2 == 0 ? 5 : 30, static_cast<std::uint8_t>(i)))
          << "H " << h << " unit " << i << ": the order is lost";
    }
    EXPECT_TRUE(p.b.Canary()) << "H " << h;
    p.Send(30, 102);  // room again
    EXPECT_EQ(p.Held().size(), 1u);
    EXPECT_EQ(p.b.ctr().rx_full, 2u);
  }
}

// A slot is free as soon as Link has taken its unit, also while a reception is under way
// in another slot: with H of 2, a unit taken between the FF and the last CF of the next
// one changes nothing for it.
TEST(CanHandOver, ATakeDuringAReceptionKeepsTheOrder) {
  Pair p(2);
  p.Send(5, 1);
  ASSERT_EQ(p.a.Offer(Unit(60, 2)), 0);
  p.rig.Run(2);  // the FF and a few CFs are on the bus
  std::vector<std::uint8_t> u;
  ASSERT_TRUE(p.b.Take(&u));
  EXPECT_EQ(u, Unit(5, 1));
  p.rig.Run(60);
  p.Send(5, 3);
  const auto held = p.Held();
  ASSERT_EQ(held.size(), 2u);
  EXPECT_EQ(held[0], Unit(60, 2));
  EXPECT_EQ(held[1], Unit(5, 3));
  EXPECT_EQ(
      p.b.ctr().rx_full + p.b.ctr().bad_frame + p.b.ctr().seq + p.b.ctr().unexpected, 0u);
}

// The setting is checked at the start: 1 to 64 is taken, 0 is the default, 65 and a
// buffer too small for H are INVALID_ARGUMENT and no transport comes up.
TEST(CanHandOver, SettingIsCheckedAtTheStart) {
  for (std::uint32_t h : {0u, 1u, 2u, 64u}) {
    can_test::Rig rig;
    auto const& a = rig.Add(0x100, 0x101, 0, 244, 0, 0, h);
    EXPECT_EQ(a.rc, 0) << "H " << h;
  }
  for (std::uint32_t h : {65u, 1000u}) {
    can_test::Rig rig;
    auto& a = rig.Add(0x100, 0x101, 0, 244, 0, 0, h);
    EXPECT_EQ(a.rc, TPP_LINK_E_INVALID_ARGUMENT) << "H " << h;
    rig.Run(100);
    EXPECT_FALSE(a.open());
  }
  can_test::Rig rig;
  EXPECT_EQ(rig.Add(0x100, 0x101, 0, 244, 0, 0, 3, 1).rc, TPP_LINK_E_INVALID_ARGUMENT)
      << "a buffer one byte short for H 3";
}

}  // namespace
