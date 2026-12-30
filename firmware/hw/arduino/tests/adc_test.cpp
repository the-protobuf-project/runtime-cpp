// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/adc_test.cpp tpp_hw_adc_* of hw/arduino over the fake
 * core: a reading, a failure told from a real 0, and the same judgement at every
 * resolution of the sketch. @ingroup fw_hw */
#include <cstdint>
#include <vector>

#include "Arduino.h"
#include "fake.hpp"
#include "gtest/gtest.h"
#include "tpp/hw.h"
#include "tpp/hw_analog.h"

extern "C" {
#include "internal.h"
}

namespace {

using fake::chip;
using fake::kPwm;
using Levels = std::vector<int>;

TEST(ArduinoAdc, ReadsAndTellsAFailureFromZero) {
  fake::reset();
  tpp_idf_entropy_start();
  EXPECT_EQ(chip.entropy, 1);
  std::uint32_t mv = 5;
  chip.millivolts = 1234;
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_OK);
  EXPECT_EQ(mv, 1234u);
  chip.millivolts = 0;
  chip.raw = 3;
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_OK);
  EXPECT_EQ(mv, 0u);
  mv = 5;
  chip.raw = 2000;
  chip.calibrated = false;  // the core says 0
  EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_E_IO);
  chip.calibrated = true;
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

TEST(ArduinoAdc, AZeroIsJudgedAlikeAtEveryResolutionOfTheSketch) {
  fake::reset();
  std::uint32_t mv = 5;
  for (int bits = 1; bits <= 16; ++bits) {
    analogReadResolution(static_cast<std::uint8_t>(bits));
    chip.raw = 3;  // the noise of a pin at 0 mV: 48 at 16 bits
    chip.calibrated = true;
    EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_OK) << bits;
    chip.raw = 400;  // about 300 mV, and no calibration data: 25 at 8 bits
    chip.calibrated = false;
    EXPECT_EQ(tpp_hw_adc_read_mv(4, &mv), TPP_LINK_E_IO) << bits;
  }
}

}  // namespace
