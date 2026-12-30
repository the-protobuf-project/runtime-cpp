// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/handover_order_test.cc The hand-over H = 1 and the next
 * frame (spec.md 4.8, Receiver): Link takes a unit that filled the hand-over before the
 * binding looks at the next frame, once; a Link that does not take it is not waited for
 * again, and the next frame is answered as the room says. With a scripted port that has
 * the frames of two units queued. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/scripted_port.hpp"

namespace {

using can_test::ScriptedNode;

/// Two units of one frame each (SFs of 3 bytes) in the port, one after the other.
void TwoUnits(ScriptedNode* r) {
  r->script.Receive({0x03, 1, 2, 3});
  r->script.Receive({0x03, 4, 5, 6});
}

// A pass stops at the unit that filled the hand-over; Link takes it; the next pass finds
// the room and takes the next unit: no CAN_RX_FULL, both units come, in order.
TEST(CanHandOverOrder, ATakeBetweenPassesKeepsBothUnits) {
  ScriptedNode r;
  TwoUnits(&r);
  r.At(1);
  EXPECT_EQ(r.script.evs.size(), 1u) << "the second frame was not looked at";
  std::vector<std::uint8_t> u;
  ASSERT_TRUE(r.node.Take(&u));
  EXPECT_EQ(u, (std::vector<std::uint8_t>{1, 2, 3}));
  r.At(2);
  ASSERT_TRUE(r.node.Take(&u));
  EXPECT_EQ(u, (std::vector<std::uint8_t>{4, 5, 6}));
  EXPECT_EQ(r.node.ctr().rx_full, 0u);
}

// The take itself does not look at the next frame: a unit that waits is handed over
// first, whatever the port holds.
TEST(CanHandOverOrder, TheTakeHandsOverBeforeLookingAtThePort) {
  ScriptedNode r;
  TwoUnits(&r);
  r.At(1);
  std::vector<std::uint8_t> u;
  ASSERT_TRUE(r.node.Take(&u));
  EXPECT_EQ(r.script.evs.size(), 1u) << "the take read a frame";
  EXPECT_EQ(r.node.ctr().rx_full, 0u);
}

// A Link that does not take the unit: the next two passes wait (the unit may have
// completed in the send phase of a step, whose pump comes after two passes), the third
// answers the next frame as the room says (here an SF is dropped and counted
// CAN_RX_FULL).
TEST(CanHandOverOrder, ALinkThatDoesNotTakeIsWaitedForTwice) {
  ScriptedNode r;
  TwoUnits(&r);
  r.At(1);
  r.At(2);
  r.At(3);
  EXPECT_EQ(r.script.evs.size(), 1u) << "waited for twice";
  EXPECT_EQ(r.node.ctr().rx_full, 0u);
  r.At(4);
  EXPECT_EQ(r.script.evs.size(), 0u);
  EXPECT_EQ(r.node.ctr().rx_full, 1u);
  std::vector<std::uint8_t> u;
  ASSERT_TRUE(r.node.Take(&u));
  EXPECT_EQ(u, (std::vector<std::uint8_t>{1, 2, 3}));
}

}  // namespace
