// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/tests/hw_sim_test.cpp hw_sim_test.cpp: the simulated chip
 * itself: what a test can trust of it (pins, the log, edges, resets, the watchdog, the
 * retained block). @ingroup fw_hw */
#include "gtest/gtest.h"
#include "tpp/hw.h"
#include "tpp/hw_sim.hpp"

namespace sim = tpp::fw::sim;

namespace {
/// Counts what the "interrupt" posted.
struct Seen {
  int calls = 0;            ///< How many.
  std::uint32_t what = 0;   ///< The last what.
  std::uint32_t value = 0;  ///< The last level.
};
/// The post function of the tests.
int32_t Post(void* ctx, std::uint32_t what, std::uint32_t value) {
  auto* s = static_cast<Seen*>(ctx);
  ++s->calls;
  s->what = what;
  s->value = value;
  return TPP_LINK_OK;
}

TEST(HwSim, AnOutputKeepsItsLevelAndEveryActionIsLogged) {
  sim::reset();
  EXPECT_EQ(sim::mode(3), sim::kUnset);
  ASSERT_EQ(tpp_hw_pin_setup(3, TPP_HW_PIN_OUTPUT, 1), 0);
  int32_t level = -1;
  ASSERT_EQ(tpp_hw_pin_read(3, &level), 0);
  EXPECT_EQ(level, 1);
  ASSERT_EQ(tpp_hw_pin_write(3, 0), 0);
  EXPECT_EQ(sim::level(3), 0);
  ASSERT_EQ(sim::action_count(), 2u);
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(0).level, 1);
  EXPECT_EQ(sim::action_at(1).kind, sim::Kind::Write);
  EXPECT_EQ(sim::action_at(1).level, 0);
  EXPECT_EQ(sim::action_at(2).pin, 0u);  // past the log: a zero action
}

TEST(HwSim, BadCallsAreRefusedWithALinkCodeAndCounted) {
  sim::reset();
  EXPECT_EQ(tpp_hw_pin_setup(64, TPP_HW_PIN_OUTPUT, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_setup(1, TPP_HW_PIN_OUTPUT, 2), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_setup(1, TPP_HW_PIN_OUTPUT_OPEN_DRAIN, 0), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_hw_pin_write(1, 1), TPP_LINK_E_BAD_STATE);  // never set up
  ASSERT_EQ(tpp_hw_pin_setup(1, TPP_HW_PIN_INPUT, 0), 0);
  EXPECT_EQ(tpp_hw_pin_write(1, 1), TPP_LINK_E_BAD_STATE);  // an input
  ASSERT_EQ(tpp_hw_pin_setup(2, TPP_HW_PIN_OUTPUT, 0), 0);
  EXPECT_EQ(tpp_hw_pin_write(2, 5), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_read(2, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_watch(2, TPP_HW_EDGE_BOTH, 0, Post, nullptr),
            TPP_LINK_E_BAD_STATE);  // an output cannot be watched
  EXPECT_EQ(sim::refusals(), 8u);
  EXPECT_EQ(sim::action_count(), 2u);  // refused calls are not actions
}

TEST(HwSim, AWatchPostsOnTheEdgesItWasAskedFor) {
  sim::reset();
  ASSERT_EQ(tpp_hw_pin_setup(4, TPP_HW_PIN_INPUT_PULL_UP, 0), 0);
  Seen seen;
  ASSERT_EQ(tpp_hw_pin_watch(4, TPP_HW_EDGE_FALLING, 7, Post, &seen), 0);
  EXPECT_TRUE(sim::watching(4));
  EXPECT_TRUE(sim::set_input(4, 0));
  EXPECT_EQ(seen.calls, 1);
  EXPECT_EQ(seen.what, 7u);
  EXPECT_EQ(seen.value, 0u);
  sim::set_input(4, 1);  // rising: not asked for
  EXPECT_EQ(seen.calls, 1);
  sim::set_input(4, 1);  // no change: no edge
  sim::set_input(4, 0);
  EXPECT_EQ(seen.calls, 2);
  ASSERT_EQ(tpp_hw_pin_watch(4, TPP_HW_EDGE_NONE, 0, nullptr, nullptr), 0);
  EXPECT_FALSE(sim::watching(4));
  sim::set_input(4, 1);
  EXPECT_EQ(seen.calls, 2);
  EXPECT_FALSE(sim::set_input(64, 1));
}

TEST(HwSim, AnInputReadsItsPullUntilTheWorldDrivesIt) {
  sim::reset();
  ASSERT_EQ(tpp_hw_pin_setup(5, TPP_HW_PIN_INPUT_PULL_UP, 0), 0);
  ASSERT_EQ(tpp_hw_pin_setup(6, TPP_HW_PIN_INPUT_PULL_DOWN, 0), 0);
  EXPECT_EQ(sim::level(5), 1);
  EXPECT_EQ(sim::level(6), 0);
  sim::set_input(5, 0);
  EXPECT_EQ(sim::level(5), 0);
}

TEST(HwSim, ResetReasonsAndTheRestartOfTheChip) {
  sim::reset();
  tpp_hw_reset why = TPP_HW_RESET_UNKNOWN;
  ASSERT_EQ(tpp_hw_reset_reason(&why), 0);
  EXPECT_EQ(why, TPP_HW_RESET_POWER_ON);
  ASSERT_EQ(tpp_hw_restart(), 0);
  EXPECT_EQ(sim::restart_requests(), 1u);
  sim::warm_restart();
  ASSERT_EQ(tpp_hw_reset_reason(&why), 0);
  EXPECT_EQ(why, TPP_HW_RESET_SOFTWARE);
  sim::crash();
  sim::warm_restart();
  tpp_hw_reset_reason(&why);
  EXPECT_EQ(why, TPP_HW_RESET_CRASH);
  sim::set_reset_reason(TPP_HW_RESET_BROWNOUT);
  tpp_hw_reset_reason(&why);
  EXPECT_EQ(why, TPP_HW_RESET_BROWNOUT);
  EXPECT_EQ(tpp_hw_reset_reason(nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(HwSim, AWarmRestartKeepsTheRetainedBlockAndAPowerLossDoesNot) {
  sim::reset();
  void* block = nullptr;
  uint32_t size = 0;
  ASSERT_EQ(tpp_hw_retained(&block, &size), 0);
  EXPECT_EQ(size, sim::kRetainedSimSize);
  EXPECT_EQ(block, static_cast<void*>(sim::retained()));
  sim::retained()[0] = 0x42;
  tpp_hw_pin_setup(1, TPP_HW_PIN_OUTPUT, 1);
  sim::warm_restart();
  EXPECT_EQ(sim::retained()[0], 0x42);
  EXPECT_EQ(sim::mode(1), sim::kUnset);  // the pins are at their reset state
  EXPECT_EQ(sim::action_count(), 0u);
  sim::power_loss();
  EXPECT_NE(sim::retained()[0], 0x42);
  sim::set_retained_size(0);
  EXPECT_EQ(tpp_hw_retained(&block, &size), TPP_LINK_E_UNSUPPORTED);
}

TEST(HwSim, TheWatchdogExpiresWhenNotFedAndAsksForARestartWithItsReason) {
  sim::reset();
  EXPECT_FALSE(sim::watchdog_armed());
  EXPECT_FALSE(sim::watchdog_expire());  // not armed: nothing to expire
  ASSERT_EQ(tpp_hw_watchdog_start(500), 0);
  EXPECT_TRUE(sim::watchdog_armed());
  EXPECT_EQ(sim::watchdog_ms(), 500u);
  ASSERT_EQ(tpp_hw_watchdog_feed(), 0);
  EXPECT_EQ(sim::watchdog_feeds(), 1u);
  EXPECT_TRUE(sim::watchdog_expire());
  EXPECT_FALSE(sim::watchdog_armed());
  EXPECT_EQ(sim::restart_requests(), 1u);
  sim::warm_restart();
  tpp_hw_reset why = TPP_HW_RESET_UNKNOWN;
  tpp_hw_reset_reason(&why);
  EXPECT_EQ(why, TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(tpp_hw_watchdog_feed(), TPP_LINK_E_BAD_STATE);  // not armed
  ASSERT_EQ(tpp_hw_watchdog_start(500), 0);
  EXPECT_EQ(tpp_hw_watchdog_start(0), 0);
  EXPECT_FALSE(sim::watchdog_armed());
  sim::watchdog_can_stop(false);
  ASSERT_EQ(tpp_hw_watchdog_start(500), 0);
  EXPECT_EQ(tpp_hw_watchdog_start(0), TPP_LINK_E_UNSUPPORTED);
  EXPECT_TRUE(sim::watchdog_armed());
}

}  // namespace
