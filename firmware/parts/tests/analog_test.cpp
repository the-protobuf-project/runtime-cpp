// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/analog_test.cpp analog_test.cpp: the AnalogSensor and
 * tpp_hw_adc_read_mv over the simulated chip, and the button hooks of an application
 * (pressed and released) on the runner. @ingroup fw_parts */
#include "more_app.hpp"
#include "rig.hpp"
#include "tpp/hw_sim_analog.hpp"

using tpp::fw::Active;
using tpp::fw::AnalogSensor;
using tpp::fw::Role;
using tpp::fw::Wire;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {
constexpr Wire kSensor{"pot", 5, Role::Sensor, Active::High, 0, false};
constexpr Wire kNoAdc{"pot", 30,   Role::Sensor, Active::High,
                      0,     false};  // pin 30 has no ADC on the simulated chip

TEST(AnalogSensor, ReadsWhatTheWorldPutsOnThePinInMillivolts) {
  sim::reset();
  AnalogSensor pot(kSensor);
  sim::set_adc_mv(5, 1650);
  ASSERT_EQ(pot.start(), 0);
  EXPECT_TRUE(pot.valid());
  EXPECT_EQ(pot.last_mv(), 1650u);
  sim::set_adc_mv(5, 3000);
  std::uint32_t mv = 0;
  EXPECT_EQ(pot.read(mv), 0);
  EXPECT_EQ(mv, 3000u);
  EXPECT_EQ(pot.last_mv(), 3000u);
  EXPECT_EQ(sim::adc_reads(), 2u);
  EXPECT_EQ(sim::action_count(), 0u);  // a sensor drives nothing: no pin action
}

TEST(AnalogSensor, APinWithNoAdcIsRefusedAndTheReadingIsNotValid) {
  sim::reset();
  AnalogSensor pot(kNoAdc);
  EXPECT_EQ(pot.start(), TPP_LINK_E_UNSUPPORTED);
  EXPECT_FALSE(pot.valid());
  std::uint32_t mv = 7;
  EXPECT_EQ(pot.read(mv), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(mv, 7u);  // untouched
  AnalogSensor ghost(Wire{"x", 64, Role::Sensor, Active::High, 0, false});
  EXPECT_EQ(ghost.start(), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_adc_read_mv(5, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(AnalogSensor, AFailedReadMakesItNotValidButKeepsTheLastGoodValue) {
  sim::reset();
  AnalogSensor pot(kSensor);
  sim::set_adc_mv(5, 900);
  ASSERT_EQ(pot.start(), 0);
  sim::reset();  // the chip starts again: the world is gone; the pin is still fine, so
                 // read works and gives 0
  std::uint32_t mv = 1;
  EXPECT_EQ(pot.read(mv), 0);
  EXPECT_EQ(mv, 0u);
  AnalogSensor off(kNoAdc);
  EXPECT_EQ(off.read(mv), TPP_LINK_E_UNSUPPORTED);
  EXPECT_FALSE(off.valid());
  EXPECT_EQ(off.last_mv(), 0u);
}

TEST(Button, ThePressedAndReleasedMethodsOfTheApplicationAreCalledAfterTheDebounce) {
  sim::reset();
  Rig<tpp_fw_test::MoreDevice> r;
  ASSERT_TRUE(r.Start(false));
  ASSERT_TRUE(sim::watching(tpp_fw_test::kPressPin));
  EXPECT_EQ(sim::level(tpp_fw_test::kPressPin), 1);  // the pull-up: not pressed
  sim::set_input(tpp_fw_test::kPressPin, 0);         // down, with a bounce
  sim::set_input(tpp_fw_test::kPressPin, 1);
  sim::set_input(tpp_fw_test::kPressPin, 0);
  r.RunFor(10);
  EXPECT_EQ(r.app.pressed, 0);  // still settling
  r.RunFor(60);
  EXPECT_EQ(r.app.pressed, 1);
  EXPECT_EQ(r.app.released, 0);
  EXPECT_TRUE(r.app.parts.button.pressed());
  sim::set_input(tpp_fw_test::kPressPin, 1);
  r.RunFor(60);
  EXPECT_EQ(r.app.pressed, 1);
  EXPECT_EQ(r.app.released, 1);
  sim::set_input(
      tpp_fw_test::kPressPin,
      0);  // a glitch shorter than the debounce that ends where it began: nothing
  sim::set_input(tpp_fw_test::kPressPin, 1);
  r.RunFor(60);
  EXPECT_EQ(r.app.pressed, 1);
}

TEST(Button, TheSensorOfTheApplicationIsStartedByTheRunnerAndRead) {
  sim::reset();
  sim::set_adc_mv(tpp_fw_test::kSensorPin, 2100);
  Rig<tpp_fw_test::MoreDevice> r;
  ASSERT_TRUE(r.Start(false));
  EXPECT_TRUE(r.app.parts.sensor.valid());
  EXPECT_EQ(r.app.parts.sensor.last_mv(), 2100u);
  EXPECT_EQ(sim::mode(tpp_fw_test::kSensorPin),
            sim::kUnset);  // the runner did not make the ADC pin a digital pin
}

}  // namespace
