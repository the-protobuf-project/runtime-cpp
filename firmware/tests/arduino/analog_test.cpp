// tpp_hw_adc_* and tpp_hw_pwm_* of hw/arduino over the fake core: the first duty of a PWM, the pins that share a timer, and the 0 of a failed reading.
#include <cstdint>
#include <vector>

#include "Arduino.h"
#include "fake.hpp"
#include "gtest/gtest.h"
#include "tpp/hw.h"
#include "tpp/hw_analog.h"

namespace {

using fake::chip;
using fake::kPwm;
using Levels = std::vector<int>;

// Makes pin an output at level and forgets what it showed before.
void safe(std::uint32_t pin, int level) {
  ASSERT_EQ(tpp_hw_pin_setup(pin, TPP_HW_PIN_OUTPUT, level), TPP_LINK_OK);
  chip.pads[pin].shown = {level};
}

TEST(ArduinoPwm, ShowsTheSafeLevelAndThenTheFirstDuty) {
  fake::reset();
  for (int c = 0; c < 8; ++c) chip.live[c] = 77;  // what other pins left in the channels
  safe(1, 1);
  ASSERT_EQ(tpp_hw_pwm_setup(1, 1000, 500), TPP_LINK_OK);
  EXPECT_TRUE(chip.pads[1].shown == Levels({1, kPwm + 4096}));
  ASSERT_EQ(tpp_hw_pwm_write(1, 1000), TPP_LINK_OK);
  delay(1);
  EXPECT_EQ(fake::shows(1), kPwm + 8192);  // a steady high
  safe(1, 0);                              // the pad leaves the PWM at once
  EXPECT_EQ(tpp_hw_pwm_write(1, 1), TPP_LINK_E_BAD_STATE);
  ASSERT_EQ(tpp_hw_pwm_stop(1), TPP_LINK_OK);
  EXPECT_TRUE(chip.pads[1].shown == Levels({0}));
  EXPECT_EQ(tpp_hw_pwm_stop(1), TPP_LINK_OK);
}

TEST(ArduinoPwm, StopWithoutASetupIsASteadyLowAndAWriteWorksAfterIt) {
  fake::reset();
  safe(2, 1);
  ASSERT_EQ(tpp_hw_pwm_setup(2, 100, 1000), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pwm_stop(2), TPP_LINK_OK);
  EXPECT_EQ(fake::shows(2), 0);
  ASSERT_EQ(tpp_hw_pin_write(2, 1), TPP_LINK_OK);  // the core's digitalWrite would do nothing here
  EXPECT_EQ(fake::shows(2), 1);
}

TEST(ArduinoPwm, FourPinsAndTheirLimits) {
  fake::reset();
  const std::uint32_t hz[5] = {10, 1000, 25000, 40000, 50};
  for (std::uint32_t i = 0; i < 4; ++i) {
    ASSERT_EQ(tpp_hw_pwm_setup(10 + i, hz[i], 1000), TPP_LINK_OK);
    EXPECT_EQ(fake::shows(10 + i), kPwm + (1 << chip.pads[10 + i].bits));
    EXPECT_GE(chip.pads[10 + i].bits, 10u);  // 1000 steps at every frequency
  }
  EXPECT_EQ(tpp_hw_pwm_setup(14, 50, 0), TPP_LINK_E_BUSY);
  EXPECT_EQ(fake::shows(14), fake::kFloating);
  ASSERT_EQ(tpp_hw_pwm_setup(10, 50, 0), TPP_LINK_OK);  // the same pin keeps its place
  for (const std::uint32_t bad : {9u, 40001u, 0u}) EXPECT_EQ(tpp_hw_pwm_setup(10, bad, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pwm_setup(10, 50, 1001), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pwm_setup(22, 50, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pwm_write(10, 1001), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pwm_write(14, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_hw_pwm_stop(49), TPP_LINK_E_INVALID_ARGUMENT);
  for (std::uint32_t i = 0; i < 4; ++i) ASSERT_EQ(tpp_hw_pwm_stop(10 + i), TPP_LINK_OK);
}

TEST(ArduinoPwm, AnotherFrequencyLeavesThePinThatSharedTheTimer) {
  fake::reset();
  ASSERT_EQ(tpp_hw_pwm_setup(15, 1000, 100), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pwm_setup(16, 1000, 200), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pwm_setup(15, 2000, 100), TPP_LINK_OK);
  EXPECT_EQ(chip.pads[15].freq, 2000u);
  EXPECT_EQ(chip.pads[16].freq, 1000u);
  EXPECT_EQ(fake::shows(16), kPwm + 200 * 8192 / 1000);
  EXPECT_EQ(tpp_hw_pwm_stop(15), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_pwm_stop(16), TPP_LINK_OK);
}

TEST(ArduinoPwm, TheTimersOfTheSketchAreNotTaken) {
  fake::reset();
  for (std::uint8_t i = 0; i < 4; ++i) ASSERT_TRUE(ledcAttach(static_cast<std::uint8_t>(30 + i), 100u + i, 8));
  safe(17, 1);
  EXPECT_EQ(tpp_hw_pwm_setup(17, 1000, 0), TPP_LINK_E_BUSY);
  EXPECT_TRUE(chip.pads[17].shown == Levels({1}));  // still its safe level
  ASSERT_TRUE(ledcDetach(33));
  EXPECT_EQ(tpp_hw_pwm_setup(17, 40000, 1000), TPP_LINK_OK);  // the crystal's clock now, which the sketch started
  EXPECT_EQ(fake::shows(17), kPwm + 512);
  EXPECT_EQ(tpp_hw_pwm_setup(17, 500, 1000), TPP_LINK_OK);
  ASSERT_TRUE(ledcAttach(34, 333, 8) == false);
  EXPECT_EQ(tpp_hw_pwm_stop(17), TPP_LINK_OK);
}

TEST(ArduinoPwm, AFailureLeavesTheSafeLevelAndNoFrozenPad) {
  fake::reset();
  safe(18, 1);
  chip.duty_stuck = true;
  EXPECT_EQ(tpp_hw_pwm_setup(18, 10, 500), TPP_LINK_E_IO);
  EXPECT_LE(chip.slept, 300u);  // the wait has an end
  EXPECT_TRUE(chip.pads[18].shown == Levels({1}));
  EXPECT_FALSE(chip.pads[18].held);
  chip.duty_stuck = false;
  chip.hold_fails = true;
  EXPECT_EQ(tpp_hw_pwm_setup(18, 10, 500), TPP_LINK_E_IO);
  chip.hold_fails = false;
  EXPECT_EQ(tpp_hw_pwm_setup(18, 10, 500), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_pwm_stop(18), TPP_LINK_OK);
}

TEST(ArduinoAdc, ReadsAndTellsAFailureFromZero) {
  fake::reset();
  chip.entropy = 1;
  std::uint32_t mv = 5;
  chip.millivolts = 1234;
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_OK);
  EXPECT_EQ(mv, 1234u);
  chip.millivolts = 0;
  chip.raw = 3;
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_OK);
  EXPECT_EQ(mv, 0u);
  mv = 5;
  chip.raw = 2000;  // no calibration data: the core says 0
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_E_IO);
  chip.wifi = true;
  chip.millivolts = 800;
  EXPECT_EQ(tpp_hw_adc_read_mv(12, &mv), TPP_LINK_E_BUSY);
  chip.adc_fails = true;
  EXPECT_EQ(tpp_hw_adc_read_mv(5, &mv), TPP_LINK_E_IO);
  EXPECT_EQ(mv, 5u);  // not touched by a failure
  EXPECT_EQ(tpp_hw_adc_read_mv(40, &mv), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_hw_adc_read_mv(49, &mv), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_adc_read_mv(4, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(chip.adc_while_entropy, 0);
  EXPECT_EQ(chip.entropy, 1);  // on again for the nonce
}

}  // namespace
