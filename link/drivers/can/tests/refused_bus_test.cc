// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/refused_bus_test.cc A write that the port refuses, on the
 * simulated bus (spec.md 4.8, "A frame that the port refuses"): a transmit queue that
 * stays full ends the transfer by N_As, one that is full for a while is no failure, and a
 * port that lacks FD under an FD link ends it at once. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/can_rawbus.hpp"

namespace {

using can_test::Raw;
using can_test::RawBus;

/// Fills the transmit queue of the port of a with frames of another identifier: a node
/// alone gets no ACK, so they never leave.
void FillQueue(Raw* a) {
  tpp_can_frame f = {};
  f.id = 0x7FF;
  f.len = 1;
  for (std::uint32_t i = 0; i < TPP_CAN_SIM_TXQ; i++) {
    ASSERT_EQ(tpp_can_write(&a->port, &f, 1000 + i), 0);
  }
  ASSERT_EQ(tpp_can_write(&a->port, &f, 2000), TPP_LINK_E_WOULD_BLOCK)
      << "the queue is full";
}

/// A unit of n bytes of a known pattern.
std::vector<std::uint8_t> Unit(std::size_t n) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(i * 3 + 1);
  }
  return v;
}

// A queue that stays full ends the transfer by N_As, 1000 ms after the first offer.
TEST(CanRefusedBus, QueueThatStaysFullEndsByNAs) {
  RawBus rig;
  Raw a(0x100, 0x101);
  ASSERT_EQ(rig.Add(&a, 0), 0);
  rig.Run(5);
  FillQueue(&a);
  ASSERT_EQ(a.Offer(Unit(100)), 0);
  rig.Run(990);
  EXPECT_EQ(a.ctr().n_as, 0u);
  EXPECT_FALSE(a.Idle());
  EXPECT_EQ(rig.bus.node[0].txn, TPP_CAN_SIM_TXQ) << "the queue stayed full";
  rig.Run(20);
  EXPECT_EQ(a.ctr().n_as, 1u);
  EXPECT_TRUE(a.Idle());
}

// The room of the queue is taken for a while (20 ms): the writes are refused and offered
// again; when a second node joins, the frames of the queue leave, the engine's frame goes
// after them and the unit crosses; no counter moves.
TEST(CanRefusedBus, QueueFullForAWhileIsNotAFailure) {
  RawBus rig;
  Raw a(0x100, 0x101), b(0x101, 0x100);
  ASSERT_EQ(rig.Add(&a, 0), 0);
  rig.Run(5);
  FillQueue(&a);
  ASSERT_EQ(a.Offer(Unit(100)), 0);
  rig.Run(20);
  EXPECT_FALSE(a.Idle());
  ASSERT_EQ(rig.Add(&b, 1), 0);
  rig.Run(300);
  std::vector<std::uint8_t> got;
  ASSERT_TRUE(b.Take(&got));
  EXPECT_EQ(got, Unit(100));
  EXPECT_TRUE(a.Idle());
  EXPECT_EQ(a.ctr().n_as + a.ctr().n_bs, 0u);
  EXPECT_EQ(b.ctr().n_cr + b.ctr().n_ar + b.ctr().bad_frame, 0u);
}

// A port that lacks a format after the start (a classic controller under an FD link)
// refuses with UNSUPPORTED: the transfer ends at once, CAN_N_AS counts it, nothing is on
// the bus.
TEST(CanRefusedBus, UnsupportedFormatEndsAtOnce) {
  RawBus rig;
  Raw a(0x100, 0x101, TPP_CAN_F_FD), b(0x101, 0x100, TPP_CAN_F_FD);
  ASSERT_EQ(rig.Add(&a, 0), 0);
  ASSERT_EQ(rig.Add(&b, 1), 0);
  rig.AddTap(2);
  rig.Run(5);
  rig.bus.node[0].classic_only = 1;
  ASSERT_EQ(a.Offer(Unit(100)), 0);
  rig.Run(10);
  EXPECT_EQ(a.ctr().n_as, 1u);
  EXPECT_TRUE(a.Idle());
  EXPECT_TRUE(rig.seen.empty());
  std::vector<std::uint8_t> got;
  EXPECT_FALSE(b.Take(&got));
}

}  // namespace
