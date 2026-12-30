// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/refused_fc_test.cc A flow control frame that the port
 * refuses (spec.md 4.8, "A frame that the port refuses"), with a scripted port:
 * WOULD_BLOCK holds the FC and offers it again under N_Ar, IO and UNSUPPORTED end the
 * reception (UNSUPPORTED counts CAN_N_AR); and the FC goes before a data frame that is
 * held. @ingroup link_can */
#include <gtest/gtest.h>

#include "link/drivers/can/tests/scripted_port.hpp"

namespace {

using can_test::ScriptedNode;

constexpr std::int32_t kIo = TPP_LINK_E_IO, kBlock = TPP_LINK_E_WOULD_BLOCK,
                       kUnsupported = TPP_LINK_E_UNSUPPORTED;

/// The first frame of a unit of 20 bytes, and its two CFs.
void Ff(ScriptedNode* r) {
  r->script.Receive({0x10, 20, 1, 2, 3, 4, 5, 6});
}
/// The peer sends the first consecutive frame of the scripted message.
void Cf1(ScriptedNode* r) {
  r->script.Receive({0x21, 7, 8, 9, 10, 11, 12, 13});
}
/// The peer sends the second consecutive frame of the scripted message.
void Cf2(ScriptedNode* r) {
  r->script.Receive({0x22, 14, 15, 16, 17, 18, 19, 20});
}

// An FC that the port refuses with WOULD_BLOCK is held and offered again at every pass;
// the reception then goes on (N_Cr runs from the confirmation) and the unit is complete
// after the two CFs.
TEST(CanRefusedFc, WouldBlockIsOfferedAgain) {
  int writes = 0;
  ScriptedNode r([&](const tpp_can_frame&) { return ++writes <= 3 ? kBlock : 0; });
  Ff(&r);
  r.Every(0, 3);
  ASSERT_EQ(r.script.offered.size(), 4u);
  EXPECT_EQ(r.Offered(0), (std::vector<std::uint8_t>{0x30, 0, 0}));
  EXPECT_EQ(r.Offered(3), r.Offered(0));
  r.script.Confirm();
  Cf1(&r);
  Cf2(&r);
  r.At(4);
  std::vector<std::uint8_t> u;
  ASSERT_TRUE(r.node.Take(&u));
  ASSERT_EQ(u.size(), 20u);
  EXPECT_EQ(u[19], 20);
  EXPECT_EQ(r.node.ctr().n_ar + r.node.ctr().n_cr + r.node.ctr().unexpected, 0u);
}

// N_Ar runs from the first offer of the FC: a queue that stays full ends the reception at
// 1000 ms, counted CAN_N_AR; the FC is dropped and not offered again, and the CF that
// comes later is unexpected.
TEST(CanRefusedFc, QueueThatNeverClearsEndsByNAr) {
  ScriptedNode r([](const tpp_can_frame&) { return kBlock; });
  Ff(&r);
  r.Every(10, 1009);
  EXPECT_EQ(r.node.ctr().n_ar, 0u);
  EXPECT_EQ(r.script.offered.size(), 1000u);
  r.At(1010);
  const std::size_t n = r.script.offered.size();
  Cf1(&r);
  r.Every(1011, 1100);
  EXPECT_EQ(r.node.ctr().n_ar, 1u);
  EXPECT_EQ(r.node.ctr().unexpected, 1u);
  EXPECT_EQ(r.script.offered.size(), n);
  EXPECT_EQ(r.Due(), UINT64_MAX);
}

// IO and UNSUPPORTED on an FC end the reception at once and the FC is not offered again;
// UNSUPPORTED counts CAN_N_AR, IO counts nothing here (the state event of the port does).
TEST(CanRefusedFc, IoAndUnsupportedEndTheReception) {
  for (const auto& c : {std::make_pair(kIo, 0u), std::make_pair(kUnsupported, 1u)}) {
    ScriptedNode r([&](const tpp_can_frame&) { return c.first; });
    Ff(&r);
    r.At(0);
    Cf1(&r);
    r.Every(1, 50);
    EXPECT_EQ(r.node.ctr().n_ar, c.second) << "code " << c.first;
    EXPECT_EQ(r.node.ctr().unexpected, 1u) << "code " << c.first;
    EXPECT_EQ(r.script.offered.size(), 1u) << "code " << c.first;
    EXPECT_TRUE(r.node.st.up);
  }
}

// A data frame that is held and an FC that is waiting: the FC goes first, and the data
// frame is still offered after it (the same bytes), so that no unit is lost without a
// counter.
TEST(CanRefusedFc, TheFcGoesFirstAndTheHeldFrameStays) {
  bool full = false;
  ScriptedNode r(
      [&](const tpp_can_frame& f) { return full && (f.data[0] >> 4) != 3 ? kBlock : 0; });
  std::vector<std::uint8_t> unit(20);
  for (std::size_t i = 0; i < unit.size(); i++) {
    unit[i] = static_cast<std::uint8_t>(i + 1);
  }
  ASSERT_EQ(r.node.Offer(unit), 0);
  r.At(0);  // the FF
  r.script.Confirm();
  r.script.Receive({0x30, 0, 0});
  full = true;
  r.At(1);  // CF 1 refused
  r.At(2);  // and again
  Ff(&r);   // the peer's first frame: an FC to send
  r.At(3);
  ASSERT_EQ(r.script.offered.size(), 4u);
  EXPECT_EQ(r.Offered(3), (std::vector<std::uint8_t>{0x30, 0, 0})) << "the FC goes first";
  r.script.Confirm();
  full = false;
  r.At(4);
  ASSERT_EQ(r.script.offered.size(), 5u);
  EXPECT_EQ(r.Offered(4), r.Offered(1)) << "the held CF is offered again after the FC";
  r.script.Confirm();
  r.At(5);
  r.script.Confirm();
  r.At(6);
  EXPECT_TRUE(r.node.Idle());
  EXPECT_EQ(r.node.ctr().n_as + r.node.ctr().n_bs + r.node.ctr().n_ar, 0u);
}

}  // namespace
