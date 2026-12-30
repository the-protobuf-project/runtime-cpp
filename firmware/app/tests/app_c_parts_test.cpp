// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/app/tests/app_c_parts_test.cpp app_c_parts_test.cpp: the button, the analog sensor and the dimmer of the C interface (tpp/firmware/app/app.h) over the real parts on the simulated chip: C code joins the
 * three, a refusal of the chip reaches C with its code, and every wrong pointer is refused. @ingroup fw_app */
#include "app_c_parts_owner.h"
#include "gtest/gtest.h"
#include "tpp/firmware/app/app_c.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_analog.hpp"

using tpp::fw::Active;
using tpp::fw::AnalogSensor;
using tpp::fw::Button;
using tpp::fw::CHandle;
using tpp::fw::Dimmer;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
namespace sim = tpp::fw::sim;

namespace {
constexpr Wire kWires[] = {{"button", 9, Role::Input, Active::Low, 0, false},
                           {"knob", 4, Role::Sensor, Active::High, 0, false},
                           {"light", 5, Role::Output, Active::Low, 1, false}};  ///< The light is lit by the low level, so its safe value is off.
constexpr Wire kNoAdc{"knob", 30, Role::Sensor, Active::High, 0, false};        ///< Pin 30 has no ADC on the simulated chip.
constexpr Wire kNoPin{"none", 64, Role::Output, Active::High, 1, false};        ///< The simulated chip has no pin 64. Safe is on.

/// The C handles on three parts.
lamp LampOf(Button& button, AnalogSensor& knob, Dimmer& light) {
  return {CHandle(button), CHandle(knob), CHandle(light), 0, 0, 0};
}

TEST(AppCParts, CCodeJoinsAButtonASensorAndADimmer) {
  sim::reset();
  sim::set_adc_mv(4, 1500);
  Runner runner;
  Button button{kWires[0], Button::Pull::Up, 30};
  AnalogSensor knob{kWires[1]};
  Dimmer light{kWires[2]};
  lamp l = LampOf(button, knob, light);
  ASSERT_TRUE(runner.wire(kWires).ok());
  ASSERT_TRUE(runner.add(button).ok() && runner.add(knob).ok() && runner.add(light).ok());
  ASSERT_TRUE(runner.watch(button, tpp::fw::Hook<bool>([&l](bool down) { lamp_button(&l, down); })).ok());
  ASSERT_TRUE(runner.start(1000).ok());
  EXPECT_FALSE(tpp_fw_button_is_pressed(&l.button));
  EXPECT_EQ(tpp_fw_analog_last_mv(&l.knob), 1500u);  // start() read it
  EXPECT_EQ(tpp_fw_dimmer_value(&l.light), 0u);

  sim::set_input(9, 0);
  runner.run_due(1001);
  EXPECT_FALSE(tpp_fw_button_is_pressed(&l.button));  // not settled yet
  runner.run_due(1040);
  EXPECT_TRUE(tpp_fw_button_is_pressed(&l.button));
  EXPECT_EQ(l.presses, 1u);
  EXPECT_EQ(l.last, TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_dimmer_value(&l.light), 500u);
  EXPECT_EQ(sim::pwm_permille(5), 500u);
  sim::set_input(9, 1);
  runner.run_due(1041);
  runner.run_due(1080);
  EXPECT_FALSE(tpp_fw_button_is_pressed(&l.button));
  EXPECT_EQ(l.releases, 1u);
  EXPECT_EQ(tpp_fw_dimmer_value(&l.light), 0u);
  EXPECT_EQ(sim::pwm_permille(5), 1000u);  // active low: off is a high pin
  EXPECT_EQ(tpp_fw_button_status(&l.button), TPP_LINK_OK);
}

TEST(AppCParts, ADimmerTakesItsLimitsAndRefusesMore) {
  sim::reset();
  Dimmer light{kWires[2]};
  ASSERT_EQ(light.start(), TPP_LINK_OK);
  const tpp_fw_dimmer d = CHandle(light);
  EXPECT_EQ(tpp_fw_dimmer_set(&d, TPP_FW_DIMMER_FULL), TPP_LINK_OK);
  for (const std::uint32_t bad : {TPP_FW_DIMMER_FULL + 1u, UINT32_MAX}) {
    EXPECT_EQ(tpp_fw_dimmer_set(&d, bad), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_fw_dimmer_value(&d), TPP_FW_DIMMER_FULL);
    EXPECT_EQ(tpp_fw_dimmer_status(&d), TPP_LINK_OK);  // the caller's mistake, no fault of the part
  }
  EXPECT_EQ(tpp_fw_dimmer_set(&d, 0), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_dimmer_value(&d), 0u);
}

TEST(AppCParts, ARefusalOfTheChipReachesCWithItsCode) {
  sim::reset();
  AnalogSensor knob{kNoAdc};
  const tpp_fw_analog s = CHandle(knob);
  std::uint32_t mv = 7;
  EXPECT_EQ(tpp_fw_analog_read(&s, &mv), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(mv, 7u);
  EXPECT_FALSE(tpp_fw_analog_is_valid(&s));
  EXPECT_EQ(tpp_fw_analog_status(&s), TPP_LINK_E_UNSUPPORTED);
  Dimmer light{kNoPin};
  const tpp_fw_dimmer d = CHandle(light);
  EXPECT_EQ(tpp_fw_dimmer_safe_value(&d), TPP_FW_DIMMER_FULL);
  EXPECT_EQ(tpp_fw_dimmer_set(&d, 1), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_dimmer_status(&d), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_dimmer_value(&d), TPP_FW_DIMMER_FULL);  // as it was
  Button button{kNoPin};
  const tpp_fw_button b = CHandle(button);
  EXPECT_NE(button.start(), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_button_status(&b), button.status());
  EXPECT_FALSE(tpp_fw_button_is_pressed(&b));
}

TEST(AppCParts, ANullPlaceForTheReadingIsRefusedBeforeTheChipIsAsked) {
  sim::reset();
  sim::set_adc_mv(4, 900);
  AnalogSensor knob{kWires[1]};
  const tpp_fw_analog s = CHandle(knob);
  std::uint32_t mv = 0;
  ASSERT_EQ(tpp_fw_analog_read(&s, &mv), TPP_LINK_OK);
  EXPECT_EQ(mv, 900u);
  const std::size_t reads = sim::adc_reads();
  EXPECT_EQ(tpp_fw_analog_read(&s, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(sim::adc_reads(), reads);
  EXPECT_TRUE(tpp_fw_analog_is_valid(&s));  // the last reading still stands
  EXPECT_EQ(tpp_fw_analog_last_mv(&s), 900u);
}

TEST(AppCParts, NullAndEmptyHandlesAreRefused) {
  const tpp_fw_button no_button{};
  const tpp_fw_analog no_sensor{};
  const tpp_fw_dimmer no_dimmer{};
  for (const bool null : {true, false}) {
    const tpp_fw_button* b = null ? nullptr : &no_button;
    const tpp_fw_analog* s = null ? nullptr : &no_sensor;
    const tpp_fw_dimmer* d = null ? nullptr : &no_dimmer;
    std::uint32_t mv = 7;
    EXPECT_FALSE(tpp_fw_button_is_pressed(b));
    EXPECT_EQ(tpp_fw_button_status(b), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_fw_analog_read(s, &mv), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(mv, 7u);
    EXPECT_EQ(tpp_fw_analog_last_mv(s), 0u);
    EXPECT_FALSE(tpp_fw_analog_is_valid(s));
    EXPECT_EQ(tpp_fw_analog_status(s), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_fw_dimmer_set(d, 1), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_fw_dimmer_value(d), 0u);
    EXPECT_EQ(tpp_fw_dimmer_safe_value(d), 0u);
    EXPECT_EQ(tpp_fw_dimmer_status(d), TPP_LINK_E_INVALID_ARGUMENT);
  }
}

}  // namespace
