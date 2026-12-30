// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/tests/pads_test.cpp pads_test.cpp: pins that commands drove, over
 * a crash on a chip whose pads keep driving: the next program puts them at their safe
 * level before anything else. @ingroup fw_pins */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/firmware/pins/pin_desk.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::PinDesk;
using tpp::fw::PinRules;
using tpp::fw::Runner;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {
/// The wiring of the program.
constexpr Wire kLed[] = {
    {"led", 2, tpp::fw::Role::Output, tpp::fw::Active::High, 0, false}};

/// A program that drives 4 high (safe low) and 41 low (safe high) by command, sets 6 up
/// as an output and then as an input, and crashes.
void CrashWhileDriving() {
  PinDesk desk;
  desk.set_rules(PinRules({.exist = ~std::uint64_t{0}}, kLed, true));
  ASSERT_TRUE(desk.setup(4, TPP_HW_PIN_OUTPUT, 0).ok() &&
              desk.write(4, 1, PinDesk::kUntilNextWrite, 0).ok());
  ASSERT_TRUE(desk.setup(41, TPP_HW_PIN_OUTPUT, 1).ok() &&
              desk.write(41, 0, PinDesk::kUntilNextWrite, 0).ok());
  ASSERT_TRUE(desk.setup(6, TPP_HW_PIN_OUTPUT, 0).ok() &&
              desk.setup(6, TPP_HW_PIN_INPUT, 0).ok());
  sim::crash();
  sim::warm_restart();
}
/// A new chip whose pads keep driving over a crash.
void NewChip() {
  sim::reset();
  sim::pads_survive(true);
}

TEST(Pads, TheSwitchOfTheChipKeepsTheLevelUntilThePinIsSetUp) {
  NewChip();
  CrashWhileDriving();
  EXPECT_EQ(sim::level(4), 1);
  EXPECT_EQ(sim::mode(4), sim::kUnset);  // the new program does not know the pin
  EXPECT_LT(tpp_hw_pin_write(4, 0), 0);
  ASSERT_EQ(tpp_hw_pin_setup(4, TPP_HW_PIN_INPUT, 0), 0);
  EXPECT_EQ(sim::level(4), 0);
  sim::pads_survive(false);
  sim::warm_restart();
  EXPECT_EQ(sim::level(41), 0);  // the other kind of chip: the pad floats
}

TEST(Pads, BootPutsCommandedPinsSafeFirst) {
  NewChip();
  CrashWhileDriving();
  Runner runner;
  ASSERT_TRUE(runner.wire(kLed).ok() && runner.boot(0).ok());
  EXPECT_TRUE(sim::is_output(4) && sim::is_output(41));
  EXPECT_EQ(sim::level(4), 0);
  EXPECT_EQ(sim::level(41), 1);
  EXPECT_EQ(sim::mode(6), sim::kUnset);  // it was an input at the end
  ASSERT_EQ(sim::action_count(), 3u);
  EXPECT_EQ(sim::action_at(0).pin, 4u);
  EXPECT_EQ(sim::action_at(1).pin, 41u);
  sim::crash();
  sim::warm_restart();
  Runner again;
  ASSERT_TRUE(again.boot(0).ok());
  EXPECT_EQ(sim::action_count(),
            0u);  // they were safe already, and nobody drove them since
  EXPECT_EQ(sim::level(41), 1);
}

TEST(Pads, ADamagedNoteOrGarbageMeansNoPin) {
  for (std::uint32_t at = 44; at < 64; ++at) {
    NewChip();
    CrashWhileDriving();
    sim::retained()[at] ^= 0x10u;
    Runner runner;
    ASSERT_TRUE(runner.boot(0).ok());
    EXPECT_EQ(sim::action_count(), 0u) << at;
  }
  NewChip();
  CrashWhileDriving();
  sim::power_loss();
  Runner runner;
  ASSERT_TRUE(runner.boot(0).ok());
  EXPECT_EQ(sim::action_count(), 0u);
}

TEST(Pads, APinThatTheNewProgramWiresIsLeftToItsWiring) {
  NewChip();
  CrashWhileDriving();
  constexpr Wire button[] = {
      {"key", 4, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};
  Runner runner;
  ASSERT_TRUE(runner.wire(button).ok() && runner.boot(0).ok());
  EXPECT_FALSE(sim::is_output(4));  // something else may drive it now
  EXPECT_EQ(sim::level(41), 1);
}

TEST(Pads, AChipWithTooLittleRetainedMemoryRemembersNothing) {
  NewChip();
  sim::set_retained_size(56);
  CrashWhileDriving();
  Runner runner;
  ASSERT_TRUE(runner.boot(0).ok());
  EXPECT_EQ(sim::action_count(), 0u);
}

}  // namespace
