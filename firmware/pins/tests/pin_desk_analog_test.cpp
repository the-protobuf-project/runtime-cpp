// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/tests/pin_desk_analog_test.cpp pin_desk_analog_test.cpp: the
 * analog inputs and the PWM outputs of the pin commands: the board's abilities, the
 * shared channels, the safe level, and the way out of a crash. @ingroup fw_pins */
#include "gtest/gtest.h"
#include "tpp/firmware/parts/dimmer.hpp"
#include "tpp/firmware/pins/pin_desk.hpp"
#include "tpp/firmware/pins/pin_memory.hpp"
#include "tpp/hw_sim_analog.hpp"

using tpp::fw::Ending;
using tpp::fw::PinDesk;
using tpp::fw::PinRules;
namespace code = tpp::fw::code;
namespace sim = tpp::fw::sim;

namespace {
constexpr std::uint64_t kLow20 = (std::uint64_t{1} << 21) - 2;  ///< Pins 1 to 20.
constexpr tpp::fw::BoardPins kBoard{.exist = (std::uint64_t{1} << 40) - 1,
                                    .refused = std::uint64_t{1} << 19,
                                    .adc = kLow20,
                                    .pwm = kLow20 | std::uint64_t{1} << 30};
/// Pin 2 has a part.
constexpr tpp::fw::Wire kWires[] = {
    {"lamp", 2, tpp::fw::Role::Output, tpp::fw::Active::High, 0, false}};
/// No hold.
constexpr std::uint64_t kStay = PinDesk::kUntilNextWrite;
/// A desk on a new chip with the rules above.
PinDesk Desk(bool open = true) {
  sim::reset();
  PinDesk d;
  d.set_rules(PinRules(kBoard, kWires, open));
  return d;
}
/// A post function that keeps nothing.
std::int32_t Drop(void*, std::uint32_t, std::uint32_t) {
  return 0;
}

TEST(PinDeskAnalog, ReadsTheVoltageOfAnAnalogInput) {
  PinDesk d = Desk();
  std::int32_t mv = -1;
  EXPECT_EQ(d.read_mv(4, mv).code, code::kFailedPrecondition);  // not set up
  ASSERT_TRUE(d.setup_analog(4).ok());
  ASSERT_TRUE(sim::set_adc_mv(4, 1234));
  ASSERT_TRUE(d.read_mv(4, mv).ok());
  EXPECT_EQ(mv, 1234);
  ASSERT_TRUE(sim::set_adc_mv(4, 70000));
  ASSERT_TRUE(d.read_mv(4, mv).ok());
  EXPECT_EQ(mv, 65535);  // the most that the proto allows
  std::int32_t level = 0;
  EXPECT_EQ(d.read(4, level).code, code::kFailedPrecondition);
  EXPECT_EQ(d.write(4, 1, kStay, 0).code, code::kFailedPrecondition);
  EXPECT_EQ(d.write_pwm(4, 1).code, code::kFailedPrecondition);
  EXPECT_EQ(d.watch(4, true, 0, &Drop, nullptr).code, code::kFailedPrecondition);
  ASSERT_TRUE(d.setup(4, TPP_HW_PIN_INPUT, 0).ok());
  EXPECT_EQ(d.read_mv(4, mv).code, code::kFailedPrecondition);  // a digital input again
}

TEST(PinDeskAnalog, ThePinRulesAndTheTableOfTheBoardComeFirst) {
  PinDesk d = Desk();
  std::int32_t mv = 0;
  for (const std::int32_t pin : {2, 19}) {
    EXPECT_EQ(d.setup_analog(pin).code, code::kPermissionDenied);
    EXPECT_EQ(d.read_mv(pin, mv).code, code::kPermissionDenied);
    EXPECT_EQ(d.setup_pwm(pin, 1000, 0).code, code::kPermissionDenied);
    EXPECT_EQ(d.write_pwm(pin, 1).code, code::kPermissionDenied);
  }
  EXPECT_EQ(d.setup_analog(64).code, code::kOutOfRange);
  EXPECT_EQ(d.setup_pwm(-1, 1000, 0).code, code::kOutOfRange);
  EXPECT_EQ(d.setup_analog(30).code, code::kInvalidArgument);  // it has a PWM and no ADC
  EXPECT_EQ(d.setup_pwm(31, 1000, 0).code, code::kInvalidArgument);
  for (const std::int32_t hz : {0, 9, 40001, -1, INT32_MAX, INT32_MIN}) {
    EXPECT_EQ(d.setup_pwm(4, hz, 0).code, code::kOutOfRange) << hz;
  }
  EXPECT_EQ(sim::action_count(), 0u);
  EXPECT_EQ(sim::refusals(), 0u);
  EXPECT_EQ(sim::adc_reads(), 0u);
  EXPECT_EQ(Desk(false).setup_analog(4).code, code::kPermissionDenied);
  EXPECT_EQ(Desk(false).setup_pwm(4, 1000, 0).code, code::kPermissionDenied);
}

TEST(PinDeskPwm, StartsAtTheSafeLevelTakesARatioAndGoesBack) {
  PinDesk d = Desk();
  ASSERT_TRUE(d.setup_pwm(4, 5000, 1).ok());
  EXPECT_EQ(sim::pwm_hz(4), 5000u);
  for (std::size_t i = 0; i < sim::action_count(); ++i) {
    EXPECT_EQ(sim::action_at(i).level,
              sim::action_at(i).kind == sim::Kind::Pwm ? 1000 : 1);
  }
  EXPECT_FALSE(d.away_from_safe());
  for (const std::int32_t bad : {-1, 1001, INT32_MAX, INT32_MIN}) {
    EXPECT_EQ(d.write_pwm(4, bad).code, code::kOutOfRange) << bad;
  }
  EXPECT_EQ(sim::pwm_permille(4), 1000u);
  ASSERT_TRUE(d.write_pwm(4, 1).ok());  // one part per thousand is not the level 1
  EXPECT_TRUE(d.away_from_safe());
  ASSERT_TRUE(d.write_pwm(4, 0).ok());
  EXPECT_TRUE(d.away_from_safe());
  EXPECT_EQ(d.next(), UINT64_MAX);
  EXPECT_EQ(d.write(4, 1, kStay, 0).code, code::kFailedPrecondition);
  d.make_safe();
  EXPECT_EQ(sim::pwm_permille(4), 1000u);
  EXPECT_FALSE(d.away_from_safe());
}

TEST(PinDeskPwm, WithNoFreeChannelNothingChanges) {
  PinDesk d = Desk();
  tpp::fw::Dimmer lamp(kWires[0]);  // the part has a channel of its own
  ASSERT_EQ(lamp.start(), 0);
  for (const std::int32_t pin : {4, 5, 6}) {
    ASSERT_TRUE(d.setup_pwm(pin, 1000, 0).ok());
  }
  EXPECT_EQ(sim::pwm_count(), sim::kPwmChannels);
  ASSERT_TRUE(d.setup(7, TPP_HW_PIN_INPUT_PULL_UP, 0).ok());
  ASSERT_TRUE(d.watch(7, true, 0, &Drop, nullptr).ok());
  ASSERT_TRUE(d.setup(8, TPP_HW_PIN_OUTPUT, 0).ok());
  ASSERT_TRUE(d.write(8, 1, kStay, 0).ok());
  const std::size_t actions = sim::action_count();
  for (const std::int32_t pin : {7, 8, 9}) {
    const Ending e = d.setup_pwm(pin, 1000, 0);
    EXPECT_EQ(e.code, code::kResourceExhausted);
    EXPECT_STREQ(e.text, "no PWM channel is free");
  }
  EXPECT_EQ(sim::action_count(), actions);
  EXPECT_TRUE(d.watched(7));
  EXPECT_EQ(sim::level(8), 1);
  EXPECT_EQ(sim::mode(9), sim::kUnset);
  ASSERT_TRUE(d.setup_pwm(5, 200, 0).ok());  // one that has a channel keeps it
  EXPECT_EQ(sim::pwm_hz(5), 200u);
  ASSERT_TRUE(d.setup(4, TPP_HW_PIN_INPUT, 0).ok());  // and one that leaves gives it back
  EXPECT_FALSE(sim::pwm_active(4));
  ASSERT_TRUE(d.setup_pwm(7, 1000, 0).ok());
  EXPECT_FALSE(d.watched(7));
  EXPECT_FALSE(sim::watching(7));
  ASSERT_TRUE(d.setup_analog(7).ok());
  EXPECT_EQ(sim::pwm_count(), 3u);
  EXPECT_TRUE(sim::pwm_active(2));  // the part never lost its own
}

TEST(PinDeskPwm, ARefusedNewModeLeavesThePwmSafeAndReachable) {
  PinDesk d = Desk();
  ASSERT_TRUE(d.setup_pwm(4, 1000, 0).ok());
  ASSERT_TRUE(d.write_pwm(4, 800).ok());
  EXPECT_EQ(d.setup(4, TPP_HW_PIN_OUTPUT_OPEN_DRAIN, 0).code,
            code::kUnimplemented);  // the simulated chip has none
  EXPECT_EQ(sim::pwm_permille(4), 0u);
  EXPECT_TRUE(d.write_pwm(4, 300).ok());
  EXPECT_EQ(sim::pwm_permille(4), 300u);
}

TEST(PinDeskPwm, ACrashedPwmPinIsDrivenSafeByTheNextStart) {
  for (const std::uint8_t safe : {std::uint8_t{0}, std::uint8_t{1}}) {
    PinDesk d = Desk();
    ASSERT_TRUE(d.setup_pwm(4, 1000, safe).ok());
    ASSERT_TRUE(d.write_pwm(4, safe != 0 ? 0 : 1000).ok());
    sim::pads_survive(true);
    sim::crash();
    sim::warm_restart();
    EXPECT_EQ(sim::level(4), 1 - safe);
    tpp::fw::DriveRememberedPins(kWires);
    EXPECT_EQ(sim::level(4), safe);
    EXPECT_EQ(sim::mode(4), TPP_HW_PIN_OUTPUT);
  }
  PinDesk d = Desk();
  ASSERT_TRUE(d.setup_pwm(4, 1000, 0).ok());
  ASSERT_TRUE(
      d.setup_analog(4).ok());  // no output any more: the next start leaves it alone
  sim::crash();
  sim::warm_restart();
  tpp::fw::DriveRememberedPins(kWires);
  EXPECT_EQ(sim::mode(4), sim::kUnset);
}

}  // namespace
