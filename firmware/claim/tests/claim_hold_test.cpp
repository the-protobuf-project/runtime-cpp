// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/tests/claim_hold_test.cpp claim_hold_test.cpp: a hold of the
 * claim button counts only while the runner sees it: a stall is no hold, and a runner
 * that sleeps between its rounds still sees a real one. @ingroup fw_claim */
#include <algorithm>

#include "claim_rig.hpp"

using tpp::fw::Life;
using tpp_fw_test::Up;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// Presses (the button is to ground) or releases the button.
void Press(bool down) {
  ASSERT_TRUE(sim::set_input(fv::kButtonPin, down ? 0 : 1));
}
/// A claimed device with the button up.
std::unique_ptr<tpp_fw_test::ClaimRig> Claimed() {
  sim::reset();
  Press(false);
  auto r = Up();
  EXPECT_EQ(r->Claim(), 0);
  r->For(5);
  EXPECT_EQ(r->runner.life(), Life::Running);
  return r;
}

TEST(ClaimHold, TwoShortPressesAroundAStallAreNoHold) {
  auto r = Claimed();
  Press(true);
  r->For(100);
  Press(false);  // nobody sees these two: a handler keeps the runner busy for 6 s
  Press(true);
  r->now += 6000;
  r->For(50);
  EXPECT_EQ(sim::restart_requests(), 0u);
  EXPECT_TRUE(sim::store_has(tpp::fw::kKeyOwner));
  Press(false);
  r->For(10000);
  EXPECT_EQ(sim::restart_requests(), 0u);
}

TEST(ClaimHold, AfterAStallTheWholeHoldIsNeededAgain) {
  auto r = Claimed();
  Press(true);
  r->For(4000);
  r->now += 1500;
  r->For(4900);
  EXPECT_EQ(sim::restart_requests(), 0u);
  r->For(200);
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyOwner));
}

TEST(ClaimHold, ARunnerThatSleepsAsLongAsItMayStillSeesARealHold) {
  auto r = Claimed();
  Press(true);
  const std::uint64_t from = r->now;
  std::uint64_t next = r->now;
  for (int i = 0; i < 1000 && sim::restart_requests() == 0; ++i) {
    r->now = std::max(next, r->now + 1);
    next = std::min(r->runner.run_due(r->now), r->now + 60000);
  }
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_LE(r->now - from, 5200u);
}

}  // namespace
