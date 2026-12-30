// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/refused_test.cc A write that the port refuses
 * (spec.md 4.8, "A frame that the port refuses"), with a scripted port and the engine of
 * the driver in virtual time: WOULD_BLOCK is offered again until N_As (N_Ar for an FC),
 * IO ends the transfer and leaves the transport to the state event of the port,
 * UNSUPPORTED ends it and counts CAN_N_AS (CAN_N_AR). @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/scripted_port.hpp"

namespace {

using can_test::ScriptedNode;

constexpr std::int32_t kIo = TPP_LINK_E_IO, kBlock = TPP_LINK_E_WOULD_BLOCK,
                       kUnsupported = TPP_LINK_E_UNSUPPORTED;

/// A unit of n bytes: 1, 2, 3 and on.
std::vector<std::uint8_t> Unit(std::size_t n) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(i + 1);
  }
  return v;
}

// WOULD_BLOCK is no failure: the frame stays and is offered again, the same bytes, at
// every ms until the port takes it; then the unit goes on and nothing is counted.
TEST(CanRefused, WouldBlockIsOfferedAgain) {
  int writes = 0;
  ScriptedNode r([&](const tpp_can_frame&) {
    ++writes;
    return writes <= 5 || writes == 8 ? kBlock : 0;
  });
  ASSERT_EQ(r.node.Offer(Unit(20)), 0);  // an FF and two CFs
  for (std::uint64_t t = 1; t < 5; t++) {
    r.At(t);
    EXPECT_EQ(r.Due(), t + 1) << "a refused frame is offered again at the next ms";
  }
  r.At(5);
  ASSERT_EQ(r.script.offered.size(), 6u)
      << "the FF is offered 5 times and taken at the sixth";
  for (const auto& f : r.script.offered) {
    EXPECT_EQ(std::vector<std::uint8_t>(f.data, f.data + f.len), r.Offered(0));
  }
  EXPECT_EQ(r.Offered(0)[0], 0x10);
  r.script.Confirm();
  r.script.Receive({0x30, 0, 0});
  r.At(6);  // CF 1 is offered and taken
  r.At(7);
  r.script.Confirm();
  r.At(8);  // CF 2: refused once (the 8th write), then taken
  r.At(9);
  ASSERT_EQ(r.script.offered.size(), 9u);
  EXPECT_EQ(r.Offered(6)[0], 0x21);
  EXPECT_EQ(r.Offered(7)[0], 0x22);
  EXPECT_EQ(r.Offered(8), r.Offered(7));
  r.script.Confirm();
  r.At(10);
  EXPECT_TRUE(r.node.Idle());
  EXPECT_EQ(r.node.ctr().n_as + r.node.ctr().n_bs, 0u);
}

// N_As runs from the first offer: a queue that stays full ends the transfer by N_As, 1000
// ms after it, counted; the frame is not offered again.
TEST(CanRefused, QueueThatNeverClearsEndsByNAs) {
  ScriptedNode r([](const tpp_can_frame&) { return kBlock; });
  r.script.now = 10;
  ASSERT_EQ(r.node.Offer({1, 2, 3}), 0);  // the first offer, at 10 ms
  r.Every(11, 1009);
  EXPECT_EQ(r.node.ctr().n_as, 0u);
  EXPECT_FALSE(r.node.Idle());
  EXPECT_EQ(r.script.offered.size(), 1000u);
  r.At(1010);
  EXPECT_EQ(r.node.ctr().n_as, 1u);
  EXPECT_TRUE(r.node.Idle());
  const std::size_t n = r.script.offered.size();
  r.Every(1011, 1100);
  EXPECT_EQ(r.script.offered.size(), n) << "a frame was offered after the abort";
  EXPECT_EQ(r.Due(), UINT64_MAX);
}

// IO (bus-off or stopped): the transfer ends and the unit is lost, nothing is counted for
// the frame, it is not offered again; the state event of the port takes the transport
// down.
TEST(CanRefused, IoEndsTheTransferAndTheStateEventTakesTheTransportDown) {
  for (bool multi : {false, true}) {
    ScriptedNode r(
        [&](const tpp_can_frame& f) { return f.data[0] == 0x10 && multi ? 0 : kIo; });
    ASSERT_EQ(r.node.Offer(Unit(multi ? 20 : 3)), 0);
    r.At(0);
    if (multi) {
      r.script.Confirm();
      r.script.Receive({0x30, 0, 0});
      r.At(1);
    }
    r.Every(2, 50);
    EXPECT_EQ(r.script.offered.size(), multi ? 2u : 1u) << "multi " << multi;
    EXPECT_TRUE(r.node.Idle());
    EXPECT_TRUE(r.node.st.up);
    EXPECT_EQ(r.node.ctr().n_as + r.node.ctr().bus_off, 0u);
    r.script.State(TPP_CAN_BUS_OFF);
    r.At(51);
    EXPECT_FALSE(r.node.st.up);
    EXPECT_EQ(r.node.ctr().bus_off, 1u);
  }
}

// UNSUPPORTED: the transfer ends at once, the unit is lost and CAN_N_AS counts it; the
// frame is not offered again and the transport stays up.
TEST(CanRefused, UnsupportedEndsTheTransferAndCountsNAs) {
  for (bool multi : {false, true}) {
    ScriptedNode r([&](const tpp_can_frame& f) {
      return f.data[0] == 0x10 && multi ? 0 : kUnsupported;
    });
    ASSERT_EQ(r.node.Offer(Unit(multi ? 20 : 3)), 0);
    r.At(0);
    if (multi) {
      r.script.Confirm();
      r.script.Receive({0x30, 0, 0});
      r.At(1);
    }
    r.Every(2, 50);
    EXPECT_EQ(r.script.offered.size(), multi ? 2u : 1u) << "multi " << multi;
    EXPECT_TRUE(r.node.Idle());
    EXPECT_TRUE(r.node.st.up);
    EXPECT_EQ(r.node.ctr().n_as, 1u);
  }
}

}  // namespace
