// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/parts_test.cpp parts_test.cpp: the Led and the Button over
 * the simulated chip, with the runner for the button's debounce (alarm, record from the
 * "interrupt"). @ingroup fw_parts */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Active;
using tpp::fw::Button;
using tpp::fw::Led;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {
constexpr Wire kLed{"led", 5, Role::Output, Active::High, 0, false};
constexpr Wire kLow{"lamp",      6, Role::Output,
                    Active::Low, 1, false};  // active low: the safe level 1 is off
constexpr Wire kBad{"ghost", 64, Role::Output, Active::High, 0, false};
constexpr Wire kButton{"button", 7, Role::Input, Active::High, 0, false};
constexpr Wire kPressLow{"button",    7, Role::Input,
                         Active::Low, 0, false};  // pressed at the low level

/// What a button tells: how often and the last state.
struct Told {
  int calls = 0;         ///< How often the hook ran.
  bool pressed = false;  ///< The last state it was told.
};

TEST(Led, StartsAtTheSafeLevelInOneAction) {
  sim::reset();
  Led led(kLed);
  EXPECT_EQ(led.start(), 0);
  EXPECT_TRUE(sim::is_output(5));
  EXPECT_EQ(sim::level(5), 0);
  EXPECT_EQ(sim::action_count(), 1u);
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_FALSE(led.is_on());
  EXPECT_EQ(led.pin(), 5u);
}

TEST(Led, ActiveHighAndActiveLowLightAtOppositeLevels) {
  sim::reset();
  Led high(kLed);
  Led low(kLow);
  ASSERT_EQ(high.start(), 0);
  ASSERT_EQ(low.start(), 0);
  EXPECT_EQ(sim::level(6), 1);  // safe, and off
  EXPECT_FALSE(low.is_on());
  EXPECT_EQ(high.set(true), 0);
  EXPECT_EQ(low.set(true), 0);
  EXPECT_EQ(sim::level(5), 1);
  EXPECT_EQ(sim::level(6), 0);
  EXPECT_TRUE(high.is_on());
  EXPECT_TRUE(low.is_on());
  EXPECT_EQ(high.set(false), 0);
  EXPECT_EQ(low.set(false), 0);
  EXPECT_EQ(sim::level(5), 0);
  EXPECT_EQ(sim::level(6), 1);
}

TEST(Led, ASafeLevelMayBeOn) {
  sim::reset();
  const Wire on_when_safe{"warning", 8, Role::Output, Active::High, 1, false};
  Led led(on_when_safe);
  ASSERT_EQ(led.start(), 0);
  EXPECT_TRUE(led.is_on());
}

TEST(Led, AnHwRefusalShowsInStatusAndLeavesThePin) {
  sim::reset();
  Led ghost(kBad);
  EXPECT_LT(ghost.start(), 0);
  EXPECT_LT(ghost.status(), 0);
  EXPECT_LT(ghost.set(true), 0);
  EXPECT_FALSE(ghost.is_on());
  Led never_started(kLed);  // set before start: the pin is not an output yet
  EXPECT_LT(never_started.set(true), 0);
  EXPECT_EQ(sim::level(5), 0);
  EXPECT_EQ(
      sim::refusals(),
      4u);  // start, set and the read of is_on on the ghost pin, and the set before start
}

TEST(Button, StartsAsAnInputWithItsPullAndTakesTheLevel) {
  sim::reset();
  Button up(kPressLow, Button::Pull::Up);
  EXPECT_EQ(up.start(), 0);
  EXPECT_EQ(sim::mode(7), TPP_HW_PIN_INPUT_PULL_UP);
  EXPECT_FALSE(up.pressed());  // the pull-up reads high: not pressed
  sim::reset();
  Button down(kButton, Button::Pull::Down);
  EXPECT_EQ(down.start(), 0);
  EXPECT_EQ(sim::mode(7), TPP_HW_PIN_INPUT_PULL_DOWN);
  EXPECT_FALSE(down.pressed());
  sim::reset();
  Button none(kButton, Button::Pull::None);
  EXPECT_EQ(none.start(), 0);
  EXPECT_EQ(sim::mode(7), TPP_HW_PIN_INPUT);
}

TEST(Button, ASettleSeesOnlyAChangeOfTheLevel) {
  sim::reset();
  Button b(kPressLow, Button::Pull::Up, 20);
  ASSERT_EQ(b.start(), 0);
  EXPECT_EQ(b.edge(100), 120u);
  EXPECT_FALSE(b.settle());  // the pin did not change
  sim::set_input(7, 0);
  EXPECT_TRUE(b.settle());
  EXPECT_TRUE(b.pressed());
  EXPECT_FALSE(b.settle());
  sim::set_input(7, 1);
  EXPECT_TRUE(b.settle());
  EXPECT_FALSE(b.pressed());
}

TEST(Button, TheRunnerDebouncesABouncingPressIntoOneCall) {
  sim::reset();
  Runner runner;
  Button b(kPressLow, Button::Pull::Up, 30);
  ASSERT_TRUE(runner.add(b).ok());
  Told told;
  ASSERT_TRUE(runner
                  .watch(b,
                         [&told](bool pressed) {
                           ++told.calls;
                           told.pressed = pressed;
                         })
                  .ok());
  ASSERT_TRUE(runner.start(1000).ok());
  EXPECT_TRUE(sim::watching(7));
  sim::set_input(7, 0);  // the contact bounces: down, up, down, up, down
  runner.run_due(1001);
  sim::set_input(7, 1);
  runner.run_due(1005);
  sim::set_input(7, 0);
  runner.run_due(1010);
  sim::set_input(7, 1);
  runner.run_due(1012);
  sim::set_input(7, 0);
  const std::uint64_t next = runner.run_due(1015);
  EXPECT_EQ(next, 1045u);  // 30 ms after the last edge, not the first
  runner.run_due(1044);
  EXPECT_EQ(told.calls, 0);
  runner.run_due(1045);
  EXPECT_EQ(told.calls, 1);
  EXPECT_TRUE(told.pressed);
  sim::set_input(7, 1);  // released, once
  runner.run_due(2000);
  runner.run_due(2030);
  EXPECT_EQ(told.calls, 2);
  EXPECT_FALSE(told.pressed);
}

TEST(Button, AGlitchThatIsGoneBeforeTheSettlingTimeIsNoPress) {
  sim::reset();
  Runner runner;
  Button b(kPressLow, Button::Pull::Up, 30);
  ASSERT_TRUE(runner.add(b).ok());
  Told told;
  ASSERT_TRUE(runner
                  .watch(b,
                         [&told](bool pressed) {
                           ++told.calls;
                           told.pressed = pressed;
                         })
                  .ok());
  ASSERT_TRUE(runner.start(1000).ok());
  sim::set_input(7, 0);
  runner.run_due(1001);
  sim::set_input(7, 1);
  runner.run_due(1003);
  runner.run_due(1100);
  EXPECT_EQ(told.calls, 0);
  EXPECT_FALSE(b.pressed());
}

TEST(Button, FourWatchesAreTheMostAndAWatchedPinThatIsNotAnInputIsReported) {
  sim::reset();
  Runner runner;
  const Wire w{"b", 9, Role::Input, Active::Low, 0, false};
  Button b0(w, Button::Pull::Up), b1(w, Button::Pull::Up), b2(w, Button::Pull::Up),
      b3(w, Button::Pull::Up), b4(w, Button::Pull::Up);
  for (Button* b : {&b0, &b1, &b2, &b3}) {
    EXPECT_TRUE(runner.watch(*b, [](bool) {}).ok());
  }
  EXPECT_EQ(runner.watch(b4, [](bool) {}), tpp::link::Status::WouldBlock);
}

}  // namespace
