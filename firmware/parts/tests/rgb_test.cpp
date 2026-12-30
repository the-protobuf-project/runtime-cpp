// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/rgb_test.cpp rgb_test.cpp: the RgbLed over the simulated
 * chip: boot first, then the colours, in the order of the actions. @ingroup fw_parts */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Active;
using tpp::fw::RgbLed;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {
constexpr Wire kRgb{"led", 8, Role::Output, Active::High, 0, false};
constexpr Wire kBad{"ghost",      64, Role::Output,
                    Active::High, 0,  false};  // the simulated chip has pins 0 to 63
constexpr std::uint32_t kWhite = 0x101010;

TEST(RgbLed, BootSendsDarkBeforeAnyLinkAndSetShowsSoftWhite) {
  sim::reset();
  RgbLed led(kRgb);
  Runner runner;
  const Wire table[] = {kRgb};
  ASSERT_TRUE(runner.wire(table).ok());
  ASSERT_TRUE(runner.add(led).ok());
  ASSERT_TRUE(runner.boot(1000).ok());
  ASSERT_EQ(sim::action_count(),
            2u);  // before anything else: the data line is an output at the safe level,
                  // then the LED is told to be dark
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(0).level, 0);
  EXPECT_EQ(sim::action_at(1).kind, sim::Kind::Rgb);
  EXPECT_EQ(sim::action_at(1).level, 0);
  EXPECT_TRUE(sim::rgb_written(8));
  ASSERT_TRUE(runner.start(1000).ok());
  ASSERT_EQ(sim::action_count(), 3u);
  EXPECT_EQ(sim::rgb(8), 0u);
  EXPECT_FALSE(led.is_on());
  EXPECT_EQ(led.set(true), 0);
  EXPECT_EQ(sim::rgb(8), kWhite);
  EXPECT_TRUE(led.is_on());
  EXPECT_EQ(led.set(false), 0);
  EXPECT_EQ(sim::rgb(8), 0u);
  EXPECT_FALSE(led.is_on());
  EXPECT_EQ(sim::action_count(), 5u);
}

TEST(RgbLed, ARestartSendsDarkFirst) {
  sim::reset();
  RgbLed led(kRgb);
  Runner runner;
  const Wire table[] = {kRgb};
  ASSERT_TRUE(runner.wire(table).ok());
  ASSERT_TRUE(runner.add(led).ok());
  ASSERT_TRUE(runner.start(1000).ok());
  ASSERT_EQ(led.set(true), 0);
  ASSERT_EQ(sim::rgb(8), kWhite);
  (void)runner.restart(2000);
  EXPECT_FALSE(led.is_on());
  ASSERT_GE(sim::action_count(), 1u);
  EXPECT_EQ(sim::action_at(sim::action_count() - 1).kind, sim::Kind::Rgb);
  EXPECT_EQ(sim::action_at(sim::action_count() - 1).level, 0);
}

TEST(RgbLed, OnlyAnLedThatNeedsTheLinkIsAwayFromSafe) {
  sim::reset();
  constexpr Wire needs{"led", 8, Role::Output, Active::High, 0, true};
  RgbLed linked(needs);
  RgbLed free_led(kRgb);
  ASSERT_EQ(linked.set(true), 0);
  ASSERT_EQ(free_led.set(true), 0);
  EXPECT_TRUE(linked.needs_link());
  EXPECT_TRUE(linked.away_from_safe());
  EXPECT_FALSE(free_led.away_from_safe());
  EXPECT_EQ(linked.make_safe(), 0);
  EXPECT_FALSE(linked.away_from_safe());
}

TEST(RgbLed, AColourOnAPinTheChipLacksIsRefusedAndStateStays) {
  sim::reset();
  RgbLed led(kBad);
  EXPECT_LT(led.start(), 0);
  EXPECT_LT(led.status(), 0);
  EXPECT_FALSE(led.is_on());
  EXPECT_LT(led.set(true), 0);
  EXPECT_FALSE(led.is_on());
  EXPECT_FALSE(sim::rgb_written(64));
}

TEST(RgbLed, TheSafeLevelOfTheWireDecidesTheFirstColour) {
  sim::reset();
  constexpr Wire lit{"led", 9, Role::Output, Active::High, 1, false};
  RgbLed led(lit);
  EXPECT_EQ(led.start(), 0);
  EXPECT_TRUE(led.is_on());
  EXPECT_EQ(sim::rgb(9), kWhite);
}

}  // namespace
