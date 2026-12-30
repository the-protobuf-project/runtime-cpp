// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/stmin_test.cc STmin holds across a block boundary
 * (spec.md 4.8, Sender): the first CF after the FC that follows a block goes when the
 * STmin of that FC has passed since the confirmation of the last CF of the block, and at
 * once when it has passed already; the first CF after the FF is not delayed. In virtual
 * time, on the sender alone and on the simulated bus. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/can_rawbus.hpp"

namespace {

using can_test::Raw;
using can_test::RawBus;

/// A unit of n bytes: 1, 2, 3 and on.
std::vector<std::uint8_t> Unit(std::size_t n) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(i + 1);
  }
  return v;
}

/// Whether the sender gives a frame at the time now.
bool Next(tpp_isotp_tx* tx, std::uint64_t now) {
  tpp_isotp_frame f;
  return tpp_isotp_tx_next(tx, now, &f) == 1;
}

// A unit of 50 bytes is an FF and 7 CFs; BS 2, STmin 5 ms. The sender is told the
// confirmations and the FCs at the times of the test.
TEST(CanStmin, SenderHoldsItAcrossABlockBoundary) {
  tpp_isotp_counters c = {};
  tpp_isotp_tx tx;
  const std::vector<std::uint8_t> unit = Unit(50);
  const std::uint8_t cts[3] = {0x30, 2, 5};
  ASSERT_EQ(tpp_isotp_tx_init(&tx, 0, 8, &c), 0);
  ASSERT_EQ(tpp_isotp_tx_start(&tx, unit.data(), 50), 0);
  ASSERT_TRUE(Next(&tx, 100));
  tpp_isotp_tx_sent(&tx, 100);
  tpp_isotp_tx_fc(&tx, 100, cts, 3);
  ASSERT_TRUE(Next(&tx, 100))
      << "the first CF after the FF has no CF before it and waits";
  tpp_isotp_tx_sent(&tx, 100);
  EXPECT_FALSE(Next(&tx, 104));
  ASSERT_TRUE(Next(&tx, 105)) << "the second CF of the block is STmin after the first";
  tpp_isotp_tx_sent(&tx, 105);
  EXPECT_FALSE(Next(&tx, 200)) << "a CF goes before the FC of the next block";
  tpp_isotp_tx_fc(&tx, 105, cts, 3);  // the FC comes at once, as a Link receiver sends it
  EXPECT_FALSE(Next(&tx, 105));
  EXPECT_FALSE(Next(&tx, 109));
  EXPECT_EQ(tpp_isotp_tx_due(&tx), 110u);
  ASSERT_TRUE(Next(&tx, 110)) << "the first CF of the next block does not go at 110";
  tpp_isotp_tx_sent(&tx, 110);
  ASSERT_TRUE(Next(&tx, 115));
  tpp_isotp_tx_sent(&tx, 115);
  tpp_isotp_tx_fc(
      &tx, 300, cts,
      3);  // an FC that comes late: STmin passed long ago, the CF goes at once
  ASSERT_TRUE(Next(&tx, 300))
      << "the first CF of the third block waits though STmin has passed";
  tpp_isotp_tx_sent(&tx, 300);
  EXPECT_EQ(c.n_as + c.n_bs + c.bad_frame + c.unexpected, 0u);
}

// The next unit has no CF before its first CF: the time of the last CF of the unit before
// is not carried over.
TEST(CanStmin, TheNextUnitStartsFree) {
  tpp_isotp_counters c = {};
  tpp_isotp_tx tx;
  const std::vector<std::uint8_t> unit = Unit(10);  // an FF and one CF
  const std::uint8_t cts[3] = {0x30, 0, 50};
  ASSERT_EQ(tpp_isotp_tx_init(&tx, 0, 8, &c), 0);
  for (std::uint64_t t : {100u, 101u}) {
    ASSERT_EQ(tpp_isotp_tx_start(&tx, unit.data(), 10), 0);
    ASSERT_TRUE(Next(&tx, t));
    tpp_isotp_tx_sent(&tx, t);
    tpp_isotp_tx_fc(&tx, t, cts, 3);
    ASSERT_TRUE(Next(&tx, t)) << "the first CF at " << t;
    EXPECT_EQ(tpp_isotp_tx_sent(&tx, t), 1);
  }
}

// On the bus: a node sends 50 bytes to a node that announces BS 2 and STmin 5; a tap
// notes the time of each frame. Every CF is 5 ms after the one before, a block boundary
// included, and the first CF follows the FF at once.
TEST(CanStmin, BusFramesAreStminApartAcrossBlocks) {
  RawBus rig;
  Raw a(0x100, 0x101), b(0x101, 0x100, 0, 244, 2, 5);
  ASSERT_EQ(rig.Add(&a, 0), 0);
  ASSERT_EQ(rig.Add(&b, 1), 0);
  rig.AddTap(2);
  rig.Run(5);
  ASSERT_EQ(a.Offer(Unit(50)), 0);
  rig.Run(100);
  std::vector<std::uint64_t> cf;
  std::uint64_t ff = 0;
  for (const auto& s : rig.seen) {
    if (s.id != 0x100) {
      continue;
    }
    if ((s.data[0] >> 4) == 1) {
      ff = s.t;
    }
    if ((s.data[0] >> 4) == 2) {
      cf.push_back(s.t);
    }
  }
  ASSERT_EQ(cf.size(), 7u);
  EXPECT_LE(cf[0] - ff, 2u) << "the first CF after the FF is not delayed";
  for (std::size_t i = 1; i < cf.size(); i++) {
    EXPECT_GE(cf[i] - cf[i - 1], 5u)
        << "CF " << i + 1 << " (a block ends after every second CF)";
  }
  std::vector<std::uint8_t> got;
  ASSERT_TRUE(b.Take(&got));
  EXPECT_EQ(got, Unit(50));
  EXPECT_EQ(a.ctr().n_as + a.ctr().n_bs + b.ctr().n_cr + b.ctr().seq + b.ctr().bad_frame,
            0u);
}

}  // namespace
