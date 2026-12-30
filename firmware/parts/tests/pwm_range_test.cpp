// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/pwm_range_test.cpp pwm_range_test.cpp: the PWM frequencies:
 * what the simulated chip refuses, and that the clock and the resolution of the ESP32-S3
 * code (hw/esp-idf/pwm_math.h) fit the divider of its driver at every frequency that is
 * accepted. This checks numbers on a computer; no board made a wave. @ingroup fw_parts */
#include "../hw/esp-idf/pwm_math.h"

#include "gtest/gtest.h"
#include "tpp/hw_analog.h"
#include "tpp/hw_sim_analog.hpp"

namespace sim = tpp::fw::sim;

namespace {
/// ledc_calculate_divisor of ESP-IDF 6.1.0 with its 8 fraction bits.
std::uint64_t Divider(std::uint32_t freq_hz, std::uint32_t bits) {
  const std::uint64_t ticks = std::uint64_t{freq_hz} << bits;
  return ((std::uint64_t{TPP_IDF_PWM_CLOCK_HZ} << 8) + ticks / 2) / ticks;
}
/// LEDC_IS_DIV_INVALID of the same file, the other way round.
bool Valid(std::uint64_t divider) {
  return divider > 0xFF && divider <= 0x3FFFF;
}

TEST(PwmRange, OneClockServesEveryFrequencyThatIsAccepted) {
  int bad = 0;
  for (std::uint32_t hz = TPP_HW_PWM_MIN_HZ; hz <= TPP_HW_PWM_MAX_HZ; ++hz) {
    const std::uint32_t bits = tpp_idf_pwm_bits(hz);
    bad += Valid(Divider(hz, bits)) && bits >= 10 && bits <= TPP_IDF_PWM_MAX_BITS ? 0 : 1;
  }
  EXPECT_EQ(bad, 0);
  EXPECT_FALSE(Valid(Divider(TPP_HW_PWM_MIN_HZ - 1,
                             TPP_IDF_PWM_MAX_BITS)));  // the reason for the lowest one
}

TEST(PwmRange, EveryPartPerThousandIsADutyOfItsOwn) {
  for (std::uint32_t bits = 10; bits <= TPP_IDF_PWM_MAX_BITS; ++bits) {
    EXPECT_EQ(tpp_idf_pwm_duty(0, bits), 0u);
    EXPECT_EQ(tpp_idf_pwm_duty(TPP_HW_PWM_FULL, bits), std::uint32_t{1} << bits);
    for (std::uint32_t p = 1; p <= TPP_HW_PWM_FULL; ++p) {
      EXPECT_GT(tpp_idf_pwm_duty(p, bits), tpp_idf_pwm_duty(p - 1, bits));
    }
  }
}

TEST(PwmRange, TheSimulatedChipRefusesWhatTheChipRefuses) {
  sim::reset();
  for (const std::uint32_t hz : {0u, 1u, TPP_HW_PWM_MIN_HZ - 1, TPP_HW_PWM_MAX_HZ + 1}) {
    EXPECT_EQ(tpp_hw_pwm_setup(5, hz, 0), TPP_LINK_E_INVALID_ARGUMENT) << hz;
  }
  EXPECT_FALSE(sim::pwm_active(5));
  EXPECT_EQ(tpp_hw_pwm_setup(5, TPP_HW_PWM_MIN_HZ, 0), 0);
  EXPECT_EQ(tpp_hw_pwm_setup(6, TPP_HW_PWM_MAX_HZ, 0), 0);
}

}  // namespace
