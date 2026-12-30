// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/fake_esp32.cpp The rest of the fake Arduino core
 * (fake.cpp): its critical sections, and the calls of esp32.h and board.h over the same
 * pads. @ingroup fw_hw */
#include "Arduino.h"
#include "board.h"
#include "fake.hpp"
extern "C" {
#include "internal.h"
}

using fake::chip;
using fake::look;
using fake::Pad;

/// Enters a critical section: counts it in the chip.
void fake_enter(portMUX_TYPE* mux) {
  chip.in_section += ++mux->depth;
}
/// Leaves a critical section.
void fake_leave(portMUX_TYPE* mux) {
  chip.in_section -= mux->depth--;
}

// The calls of esp32.h, over the same pads.
extern "C" {
/// 1 when pin is a pad of the chip that is not one of the missing 22 to 25.
int tpp_idf_pin_valid(uint32_t pin) {
  return pin < TPP_IDF_PINS && (pin < 22 || pin > 25);
}
/// What the peripheral manager notes for pin.
tpp_hw_arduino_use tpp_hw_arduino_pin_use(uint32_t pin) {
  return chip.pads[pin].use;
}
/// Sets the output register of pin to level.
void tpp_hw_arduino_level(uint32_t pin, int32_t level) {
  chip.pads[pin].out = level, look();
}
/// Freezes the pad, a PWM at the high level at worst; 1, or 0 when the test makes it
/// fail.
int tpp_hw_arduino_hold(uint32_t pin) {
  Pad& p = chip.pads[pin];
  if (chip.hold_fails) {
    return 0;
  }
  p.held = true;  // a PWM stops where it is in its period: at worst at the high level,
                  // whatever its duty is
  if (p.use == TPP_HW_ARDUINO_PWM) {
    p.shown.push_back(chip.live[p.channel] != 0 ? 1 : 0);
  }
  return 1;
}
/// Lets the frozen pad go.
void tpp_hw_arduino_release(uint32_t pin) {
  chip.pads[pin].held = false, look();
}
/// Makes the interrupt service; 1, or 0 when the test makes it fail.
int tpp_hw_arduino_interrupts(void) {
  return (chip.service = !chip.service_fails) ? 1 : 0;
}
/// 1 when the chip has calibration data for the ADC.
int tpp_hw_arduino_adc_calibrated(uint32_t) {
  return chip.calibrated ? 1 : 0;
}
/// 1 when Wi-Fi has the ADC of pin (ADC2, the pins above 10).
int tpp_hw_arduino_adc_taken(uint32_t pin) {
  return chip.wifi && pin > 10 ? 1 : 0;
}
/// The ADC starts to feed the random numbers.
void tpp_board_entropy_enable(void) {
  chip.entropy = 1;
}
/// The ADC stops feeding the random numbers.
void tpp_board_entropy_disable(void) {
  chip.entropy = 0;
}
}
