// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/include/tpp/hw_sim_analog.hpp hw_sim_analog.hpp: the analog side
 * of the simulated chip (tpp/hw_analog.h): the voltage the world puts on a pin, and what
 * the PWM pins show. Same rules as hw_sim.hpp: one chip per program, no heap, no clock.
 * sim::reset() and power_loss() put all of it back; sim::warm_restart() keeps the
 * voltages (the world) and drops the PWM outputs. @ingroup fw_hw */
#ifndef TPP_HW_SIM_ANALOG_HPP_
#define TPP_HW_SIM_ANALOG_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/hw_analog.h"
#include "tpp/hw_sim.hpp"

namespace tpp::fw::sim {

/// The first pin with an ADC on the simulated chip: pins 1 to 20, as on the ESP32-S3.
inline constexpr std::uint32_t kAdcFirstPin = 1;
inline constexpr std::uint32_t kAdcLastPin = 20;  ///< The last pin with an ADC.
/// PWM pins the simulated chip can carry at the same time, as the four timers of the
/// ESP32-S3.
inline constexpr std::size_t kPwmChannels = 4;

/// The world puts mv millivolts on pin; tpp_hw_adc_read_mv gives it back. False for a pin
/// outside the chip. @param pin the pin number @param mv the millivolts @return false for
/// a pin outside the chip
bool set_adc_mv(std::uint32_t pin, std::uint32_t mv);
/// How many conversions were asked since the chip started (refused ones too). @return how
/// many conversions were asked since the chip started (refused ones too)
std::size_t adc_reads();
/// True when tpp_hw_pwm_setup made pin a PWM output since the chip started. @param pin
/// the pin number @return true when tpp_hw_pwm_setup made pin a PWM output since the chip
/// started
bool pwm_active(std::uint32_t pin);
/// The duty of a PWM pin, in parts per thousand of high time (0 when it is not one).
/// @param pin the pin number @return the duty of a PWM pin, in parts per thousand of high
/// time (0 when it is not one)
std::uint32_t pwm_permille(std::uint32_t pin);
/// The frequency a PWM pin was set up with (0 when it is not one). @param pin the pin
/// number @return the frequency a PWM pin was set up with (0 when it is not one)
std::uint32_t pwm_hz(std::uint32_t pin);
/// How many PWM pins there are now. @return how many PWM pins there are now
std::size_t pwm_count();

}  // namespace tpp::fw::sim

#endif  // TPP_HW_SIM_ANALOG_HPP_
