// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/fault_test.cc The binding under faults on the simulated
 * bus (spec.md 4.8): a stream, frame loss, a bus-off and its recovery, two links on one
 * bus, and the interop workload. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/can_rig.hpp"

namespace {

using can_test::Rig;

/// n bytes of a pattern that starts at seed.
std::vector<std::uint8_t> Bytes(std::size_t n, std::uint8_t seed) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(seed + i * 5);
  }
  return v;
}

/// A reply stream of ten items crosses the bus, classic or FD; the call ends OK with the
/// items in order.
void RunStream(std::uint32_t flags) {
  Rig rig;
  auto& a = rig.Add(0x200, 0x201, flags);
  auto& b = rig.Add(0x201, 0x200, flags);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  ASSERT_EQ(a.Call(Bytes(8, 1), rig.now, 34), 0);
  ASSERT_TRUE(rig.Until([&] { return !a.call_status.empty(); }, 20000))
      << "the stream did not end";
  EXPECT_EQ(a.call_status[0], 0u);
  ASSERT_EQ(a.items.size(), 10u);
  for (std::size_t i = 0; i < a.items.size(); i++) {
    EXPECT_EQ(a.items[i], std::vector<std::uint8_t>(20, static_cast<std::uint8_t>(i)));
  }
}

TEST(CanFaults, StreamClassic) {
  RunStream(0);
}
TEST(CanFaults, StreamFd) {
  RunStream(TPP_CAN_F_FD);
}

TEST(CanFaults, LostFramesAreRepairedByLink) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0);
  auto& b = rig.Add(0x101, 0x100, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  tpp_can_sim_loss(&rig.bus, 20, 7);  // 2 percent of the frames are lost to the peer
  for (std::uint8_t i = 0; i < 20; i++) {
    const std::size_t before = a.pub_status.size();
    ASSERT_EQ(a.Publish(Bytes(20, i), rig.now, true), 0);
    ASSERT_TRUE(rig.Until([&] { return a.pub_status.size() > before; }, 30000))
        << "publish " << int(i);
    EXPECT_EQ(a.pub_status.back(), 0u);
  }
  EXPECT_EQ(b.messages.size(),
            20u);  // each exactly once: a repeated unit is a duplicate that Link drops
  EXPECT_GT(a.ctr().n_bs + a.ctr().n_as + b.ctr().n_cr + b.ctr().seq +
                a.ctr().unexpected + b.ctr().unexpected,
            0u)
      << "the loss was not seen";
}

TEST(CanFaults, DroppedFlowControlEndsByNBsAndLinkRepairs) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0);
  auto& b = rig.Add(0x101, 0x100, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  tpp_can_sim_drop(
      &rig.bus, 1,
      1);  // the next frame b sends is lost: the FC of the unit that a is about to send
  ASSERT_EQ(a.Publish(Bytes(100, 4), rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.messages.empty(); }, 20000));
  EXPECT_EQ(a.ctr().n_bs, 1u) << "the sender waited 1000 ms for an FC that never came";
  EXPECT_EQ(b.messages.size(), 1u);
}

TEST(CanFaults, ReceiveQueueOverrunLosesTheUnitAndBlockSizePasses) {
  Rig overrun;
  auto& a = overrun.Add(0x100, 0x101, 0);
  auto& b = overrun.Add(0x101, 0x100,
                        0);  // BS 0, STmin 0: every frame of the unit arrives at once
  ASSERT_TRUE(overrun.Until([&] { return a.open() && b.open(); }, 5000));
  tpp_can_sim_set_rxq(&overrun.bus, 1, 3);
  b.period = 20;  // a slow application: 20 ms between two looks at the port
  ASSERT_EQ(a.Publish(Bytes(200, 6), overrun.now, false), 0);
  overrun.Run(500);
  EXPECT_GT(b.ctr().rx_overrun, 0u);
  EXPECT_TRUE(b.messages.empty());
  Rig paced;
  auto& c = paced.Add(0x100, 0x101, 0);
  auto& d = paced.Add(0x101, 0x100, 0, 244, 3, 1);  // BS 3, STmin 1 ms
  ASSERT_TRUE(paced.Until([&] { return c.open() && d.open(); }, 5000));
  tpp_can_sim_set_rxq(&paced.bus, 1, 3);
  d.period = 20;
  ASSERT_EQ(c.Publish(Bytes(200, 6), paced.now, false), 0);
  ASSERT_TRUE(paced.Until([&] { return !d.messages.empty(); }, 3000));
  EXPECT_EQ(d.ctr().rx_overrun, 0u);
}

TEST(CanFaults, BusOffIsTransportDownAndRecoveryIsANewSession) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0);
  auto& b = rig.Add(0x101, 0x100, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  const std::size_t lost_before = a.events.size();
  tpp_can_sim_bus_off(&rig.bus, 0, 0, 0);  // manual recovery: the binding asks after 1 s
  rig.Run(50);
  EXPECT_FALSE(a.open()) << "bus-off is transport down";
  EXPECT_GT(a.events.size(), lost_before);
  EXPECT_EQ(a.ctr().bus_off, 1u);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 20000))
      << "no new session after the recovery";
  ASSERT_EQ(a.Publish(Bytes(10, 1), rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.messages.empty(); }, 5000));
}

TEST(CanFaults, TwoLinksOnOneBusKeepApart) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0);
  auto& b = rig.Add(0x101, 0x100, 0);
  auto& c = rig.Add(0x300, 0x301, TPP_CAN_F_EXT);
  auto& d = rig.Add(0x301, 0x300, TPP_CAN_F_EXT);
  ASSERT_TRUE(
      rig.Until([&] { return a.open() && b.open() && c.open() && d.open(); }, 8000));
  ASSERT_EQ(a.Publish(Bytes(100, 1), rig.now, true), 0);
  ASSERT_EQ(c.Publish(Bytes(100, 2), rig.now, true), 0);
  ASSERT_TRUE(
      rig.Until([&] { return !b.messages.empty() && !d.messages.empty(); }, 8000));
  EXPECT_EQ(b.messages[0], Bytes(100, 1));
  EXPECT_EQ(d.messages[0], Bytes(100, 2));
  // the 11-bit identifiers 0x100 and 0x101 beat the 29-bit 0x300 and 0x301 whenever both
  // wait: the bus carried both formats
  EXPECT_NE(tpp_can_sim_last_id(&rig.bus, 0), 0xFFFFFFFFu);
}

TEST(CanFaults, TwoThousandMessagesOverALossyBus) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0);
  auto& b = rig.Add(0x101, 0x100, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  tpp_can_sim_loss(&rig.bus, 10, 99);  // 1 percent of the frames
  std::size_t done = 0;
  for (std::uint32_t i = 0; i < 2000 && rig.now < 3000000; i++) {
    const std::size_t before = a.pub_status.size();
    while (a.Publish(Bytes(12 + i % 20, static_cast<std::uint8_t>(i)), rig.now, true) !=
           0) {
      rig.Run(1);
    }
    ASSERT_TRUE(rig.Until([&] { return a.pub_status.size() > before; }, 60000))
        << "message " << i;
    done += a.pub_status.back() == 0u;
  }
  EXPECT_EQ(done, 2000u);
  EXPECT_EQ(b.messages.size(), 2000u);
}

}  // namespace
