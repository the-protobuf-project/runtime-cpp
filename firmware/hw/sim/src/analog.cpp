// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/analog.cpp analog.cpp: tpp/hw_analog.h on the simulated
 * chip: the voltage of each pin is what the test says, and a PWM pin remembers its
 * frequency and duty. Every PWM action is in the log of the chip (Kind::Pwm, in the order
 * of the actions); a PWM pin that was a digital output also shows 1 for a steady high and
 * 0 for any other duty. @ingroup fw_hw */
#include "state.hpp"
#include "tpp/hw_sim_analog.hpp"

namespace tpp::fw::sim {
namespace {

/// What the analog side holds.
struct Analog {
  std::uint32_t mv[kPins] = {};    ///< The voltage the world puts on a pin.
  bool pwm[kPins] = {};            ///< The pin is a PWM output.
  std::uint32_t duty[kPins] = {};  ///< Its duty in parts per thousand.
  std::uint32_t hz[kPins] = {};    ///< Its frequency.
  std::size_t used = 0;            ///< PWM pins now.
  std::size_t reads = 0;           ///< Conversions asked.
};
Analog g_analog{};  ///< The analog side of the one chip.

/// Puts the action in the log of the chip. @param pin the pin @param permille the duty in
/// parts per thousand @param hz the frequency
void note(std::uint32_t pin, std::uint32_t permille, std::int32_t hz) {
  State& s = g_state;
  if (s.count < kLogSize) {
    s.log[s.count] = Action{pin, static_cast<std::int32_t>(permille), hz, Kind::Pwm};
  }
  ++s.count;
}

/// A digital output on a PWM pin shows high only for a steady high. @param pin the pin
/// @param permille the duty in parts per thousand
void mirror(std::uint32_t pin, std::uint32_t permille) {
  if (g_state.is_set[pin] && g_state.mode[pin] == TPP_HW_PIN_OUTPUT) {
    g_state.drive[pin] = permille == TPP_HW_PWM_FULL ? 1 : 0;
  }
}

}  // namespace

void clear_analog(bool world) {
  for (std::uint32_t i = 0; i < kPins; ++i) {
    g_analog.pwm[i] = false;
    g_analog.duty[i] = g_analog.hz[i] = 0;
    if (world) {
      g_analog.mv[i] = 0;
    }
  }
  g_analog.used = 0;
  if (world) {
    g_analog.reads = 0;
  }
}

bool set_adc_mv(std::uint32_t pin, std::uint32_t mv) {
  if (pin >= kPins) {
    return false;
  }
  g_analog.mv[pin] = mv;
  return true;
}
std::size_t adc_reads() {
  return g_analog.reads;
}
bool pwm_active(std::uint32_t pin) {
  return pin < kPins && g_analog.pwm[pin];
}
std::uint32_t pwm_permille(std::uint32_t pin) {
  return pwm_active(pin) ? g_analog.duty[pin] : 0;
}
std::uint32_t pwm_hz(std::uint32_t pin) {
  return pwm_active(pin) ? g_analog.hz[pin] : 0;
}
std::size_t pwm_count() {
  return g_analog.used;
}

}  // namespace tpp::fw::sim

using namespace tpp::fw::sim;

extern "C" int32_t tpp_hw_adc_read_mv(uint32_t pin, uint32_t* mv) {
  ++g_analog.reads;
  if (pin >= kPins || mv == nullptr) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (pin < kAdcFirstPin || pin > kAdcLastPin) {
    return refuse(TPP_LINK_E_UNSUPPORTED);
  }
  *mv = g_analog.mv[pin];
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pwm_setup(uint32_t pin, uint32_t freq_hz,
                                    uint32_t start_permille) {
  if (pin >= kPins || freq_hz < TPP_HW_PWM_MIN_HZ || freq_hz > TPP_HW_PWM_MAX_HZ ||
      start_permille > TPP_HW_PWM_FULL) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (!g_analog.pwm[pin]) {
    if (g_analog.used >= kPwmChannels) {
      return refuse(TPP_LINK_E_BUSY);
    }
    ++g_analog.used;
  }
  g_analog.pwm[pin] = true;
  g_analog.hz[pin] = freq_hz;
  g_analog.duty[pin] = start_permille;
  mirror(pin, start_permille);
  note(pin, start_permille, static_cast<std::int32_t>(freq_hz));
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pwm_write(uint32_t pin, uint32_t permille) {
  if (pin >= kPins || permille > TPP_HW_PWM_FULL) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (!g_analog.pwm[pin]) {
    return refuse(TPP_LINK_E_BAD_STATE);
  }
  g_analog.duty[pin] = permille;
  mirror(pin, permille);
  note(pin, permille, 0);
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pwm_stop(uint32_t pin) {
  if (pin >= kPins) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (!g_analog.pwm[pin]) {
    return TPP_LINK_OK;
  }
  g_analog.pwm[pin] = false;
  g_analog.duty[pin] = g_analog.hz[pin] = 0;
  --g_analog.used;
  return TPP_LINK_OK;
}
