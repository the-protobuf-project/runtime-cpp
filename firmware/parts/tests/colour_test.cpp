// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/colour_test.cpp colour_test.cpp: show(Colour) of the RgbLed
 * over the simulated chip: what is sent, what is_on() and the safe state make of it, and
 * a refusal. @ingroup fw_parts */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Active;
using tpp::fw::Colour;
using tpp::fw::RgbLed;
using tpp::fw::Role;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {

TEST(Colour, IsSentAsItIsAndReadBack) {
  sim::reset();
  RgbLed led(Wire{"led", 48, Role::Output, Active::High, 0, false});
  EXPECT_EQ(led.show({1, 128, 255}), 0);
  EXPECT_EQ(sim::rgb(48), 0x0180FFu);
  EXPECT_TRUE(led.colour() == (Colour{1, 128, 255}));
  EXPECT_TRUE(led.is_on());
  EXPECT_EQ(led.show(tpp::fw::kDark), 0);
  EXPECT_FALSE(led.is_on());
  EXPECT_EQ(led.set(true), 0);
  EXPECT_TRUE(led.colour() == RgbLed::kSoftWhite);
}

TEST(Colour, AnyColourButTheSafeOneIsAwayFromSafe) {
  sim::reset();
  RgbLed led(Wire{"led", 8, Role::Output, Active::High, 0, true});
  EXPECT_FALSE(led.away_from_safe());
  ASSERT_EQ(led.show({0, 0, 1}), 0);
  EXPECT_TRUE(led.away_from_safe());
  EXPECT_EQ(led.make_safe(), 0);
  EXPECT_EQ(sim::rgb(8), 0u);
  EXPECT_FALSE(led.away_from_safe());
  RgbLed lit(Wire{"lit", 9, Role::Output, Active::High, 1,
                  true});  // the safe state of this one is the soft white
  ASSERT_EQ(lit.show({0, 40, 0}), 0);
  EXPECT_TRUE(lit.is_on());
  EXPECT_TRUE(lit.away_from_safe());
  EXPECT_EQ(lit.make_safe(), 0);
  EXPECT_EQ(sim::rgb(9), 0x101010u);
  EXPECT_FALSE(lit.away_from_safe());
}

TEST(Colour, ARefusedColourLeavesTheStateAsItWas) {
  sim::reset();
  RgbLed bad(Wire{"bad", 64, Role::Output, Active::High, 0,
                  false});  // the simulated chip has pins 0 to 63
  RgbLed wide(Wire{"wide", 304, Role::Output, Active::High, 0,
                   false});  // 304 is 48 in one byte: it must not reach pin 48
  for (RgbLed* led : {&bad, &wide}) {
    EXPECT_LT(led->show({1, 2, 3}), 0);
    EXPECT_LT(led->status(), 0);
    EXPECT_FALSE(led->is_on());
  }
  EXPECT_FALSE(sim::rgb_written(48));
}

}  // namespace
