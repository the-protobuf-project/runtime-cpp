// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/handover_measure_test.cc What the hand-over H costs a
 * link that is busy in both directions (spec.md 4.8, Receiver; link#23): two nodes on the
 * simulated bus, each with N acknowledged publishes of 200 bytes for the other, all
 * offered as fast as the link takes them, for H of 1, 2 and 4, as classic and as FD
 * frames, with an application that looks at its port every millisecond and one that looks
 * every 5 ms. The table is printed; the test asserts only that every message was
 * acknowledged and delivered once. Link's ack_timeout is its default, 400 ms; the time is
 * virtual (the clock of the rig). @ingroup link_can */
#include <gtest/gtest.h>

#include <cstdio>

#include "link/drivers/can/tests/can_rig.hpp"

namespace {

using can_test::Node;
using can_test::Rig;

constexpr std::uint32_t kMessages = 150;  // for each direction

/// The retransmissions that Link counted at a node.
std::uint32_t Retransmits(Node& n) {
  tpp_link_counters c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  return tpp_link_get_counters(n.link(), &c) == 0 ? c.retransmits : 0xFFFFFFFFu;
}

/// Offers publishes at n, as many as it takes, until it has issued kMessages.
void Offer(Rig& rig, Node& n, std::uint32_t* issued) {
  while (*issued < kMessages) {
    const std::vector<std::uint8_t> p(200, static_cast<std::uint8_t>(*issued));
    if (n.Publish(p, rig.now, true) != 0) {
      return;
    }
    ++*issued;
  }
}

/// Runs the workload with the hand-over h, the frame flags and the period of the
/// application in ms; prints a row and checks that nothing was lost.
void Measure(std::uint32_t h, std::uint32_t flags, std::uint32_t period,
             std::uint32_t slow = 0) {
  Rig rig;
  Node& a = rig.Add(0x100, 0x101, flags, 244, 0, 0, h);
  Node& b = rig.Add(0x101, 0x100, flags, 244, 0, 0, h);
  a.period = period;
  b.period = slow != 0 ? slow : period;
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000));
  const std::uint64_t start = rig.now;
  std::uint32_t ia = 0, ib = 0;
  while (rig.now - start < 600000 &&
         (a.pub_status.size() < kMessages || b.pub_status.size() < kMessages)) {
    Offer(rig, a, &ia);
    Offer(rig, b, &ib);
    rig.Run(1);
  }
  const auto& ca = a.ctr();
  const auto& cb = b.ctr();
  std::printf(
      "HANDOVER %s, loops %u and %u ms, H %u: %u messages, %llu ms, CAN_RX_FULL %u, "
      "CAN_FC_ABORT %u, Link retransmits %u\n",
      (flags & TPP_CAN_F_FD) != 0 ? "FD     " : "classic", a.period, b.period, h,
      2 * kMessages, static_cast<unsigned long long>(rig.now - start),
      ca.rx_full + cb.rx_full, ca.fc_abort + cb.fc_abort,
      Retransmits(a) + Retransmits(b));
  ASSERT_EQ(a.pub_status.size(), kMessages);
  ASSERT_EQ(b.pub_status.size(), kMessages);
  EXPECT_EQ(a.messages.size(), kMessages);
  EXPECT_EQ(b.messages.size(), kMessages);
  EXPECT_EQ(ca.bad_frame + cb.bad_frame + ca.seq + cb.seq + ca.n_as + cb.n_as + ca.n_ar +
                cb.n_ar,
            0u);
}

TEST(CanHandOverCost, Classic) {
  for (std::uint32_t period : {1u, 5u}) {
    for (std::uint32_t h : {1u, 2u, 4u}) {
      Measure(h, 0, period);
    }
  }
  for (std::uint32_t h : {1u, 2u, 4u}) {
    Measure(h, 0, 1, 20);
  }
}

TEST(CanHandOverCost, Fd) {
  for (std::uint32_t period : {1u, 5u}) {
    for (std::uint32_t h : {1u, 2u, 4u}) {
      Measure(h, TPP_CAN_F_FD | TPP_CAN_F_BRS, period);
    }
  }
}

}  // namespace
