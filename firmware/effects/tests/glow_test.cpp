// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/effects/tests/glow_test.cpp glow_test.cpp: a Glow on an RgbLed over the
 * simulated chip: the frames, silence when nothing changes, a refused colour and a full
 * table of alarms. @ingroup fw_effects */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Active;
using tpp::fw::Glow;
using tpp::fw::RgbLed;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {
/// A runner that has started and a Glow on an LED.
struct Desk {
  std::uint64_t now = 1000;  ///< The clock.
  Runner runner;             ///< The runner.
  RgbLed led;                ///< The part.
  Glow glow{led};            ///< What is tested.
  /// Starts on a pin.
  explicit Desk(std::uint32_t pin)
      : led(Wire{"led", pin, Role::Output, Active::High, 0, false}) {
    sim::reset();
    (void)runner.start(now);
  }
  /// The time passes, a round every millisecond; how many rounds the runner asked for.
  std::uint32_t Run(std::uint32_t ms) {
    std::uint32_t wanted = 0;
    for (const std::uint64_t end = now + ms; now < end;) {
      wanted += runner.run_due(++now) != UINT64_MAX ? 1u : 0u;
    }
    return wanted;
  }
};

TEST(Glow, FadesThenStandsStillAndSleeps) {
  Desk d(48);
  d.glow.to(d.runner, {0, 40, 0}, 600);
  d.Run(300);
  EXPECT_EQ(sim::rgb(48), 0x000A00u);  // half way
  d.Run(400);
  EXPECT_EQ(sim::rgb(48), 0x002800u);
  EXPECT_LE(sim::action_count(), 600u / Glow::kFrameMs + 1);
  const std::size_t sent = sim::action_count();
  EXPECT_EQ(d.Run(60000), 0u);  // no alarm and no colour
  EXPECT_EQ(sim::action_count(), sent);
  d.glow.to(d.runner, {0, 40, 0}, 600);  // the same again
  d.Run(1000);
  EXPECT_EQ(sim::action_count(), sent);
}

TEST(Glow, BreathesUntilTheNextColourWithOneAlarm) {
  Desk d(48);
  for (int i = 0; i < 100; ++i) {
    d.glow.breathe(d.runner, {0, 4, 12}, {0, 12, 48}, 4000,
                   800);  // many calls keep one alarm
  }
  std::size_t free_alarms = 0;
  while (d.runner.once(UINT64_MAX - 1, [](std::uint64_t) {}).ok()) {
    ++free_alarms;
  }
  EXPECT_EQ(free_alarms, tpp::fw::AlarmTable::kMax - 1);
  d.Run(2800);
  EXPECT_EQ(sim::rgb(48) & 0xFFu, 48u);
  const std::size_t before = sim::action_count();
  d.Run(1000);
  EXPECT_LE(sim::action_count() - before, 40u);  // at most 40 frames a second
  EXPECT_GE(sim::action_count() - before, 15u);
}

TEST(Glow, ARefusedColourIsTriedAgainEverySecond) {
  Desk d(64);  // the simulated chip has no pin 64
  const std::size_t before = sim::refusals();
  d.glow.to(d.runner, {40, 0, 0}, 0);
  d.Run(5500);
  EXPECT_EQ(sim::refusals() - before, 6u);
  EXPECT_LT(d.led.status(), 0);
}

TEST(Glow, WithNoAlarmFreeItShowsTheEndAtOnce) {
  Desk d(48);
  while (d.runner.once(UINT64_MAX - 1, [](std::uint64_t) {}).ok()) {}
  d.glow.to(d.runner, {40, 0, 0}, 600);
  EXPECT_EQ(sim::rgb(48), 0x280000u);
  d.glow.breathe(d.runner, {0, 0, 12}, {0, 0, 48}, 4000, 600);
  EXPECT_EQ(sim::rgb(48), 0x000030u);
}

}  // namespace
