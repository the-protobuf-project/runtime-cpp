// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/arduino/tests/fake.hpp What a test sees of the fake Arduino core (fake.cpp): the pads, everything that each pad has shown, and switches for what can fail. @ingroup fw_hw */
#ifndef TPP_TESTS_ARDUINO_FAKE_HPP_
#define TPP_TESTS_ARDUINO_FAKE_HPP_

#include <cstdint>
#include <vector>

#include "esp32.h"

namespace fake {

/// What a pad shows when nothing of the chip drives it.
constexpr int kFloating = -1;
/// What a pad shows as a PWM output of duty d (a register value): kPwm + d.
constexpr int kPwm = 100000;

/// One pad and the peripheral behind it.
struct Pad {
  tpp_hw_arduino_use use = TPP_HW_ARDUINO_OTHER;  ///< The peripheral manager's note.
  std::uint8_t mode = 0;                          ///< The last mode of pinMode.
  int out = 0;                                    ///< The output register.
  bool drives = false;                            ///< The output is enabled.
  bool held = false;                              ///< gpio_hold_en froze the pad.
  int in = 0;                                     ///< What the world puts on the pad.
  int channel = -1;                               ///< The channel of a PWM.
  std::uint32_t freq = 0;                         ///< Its frequency.
  std::uint32_t bits = 0;                         ///< Its resolution.
  std::vector<int> shown;                         ///< Every level that the pad has shown since the start, without repeats.
  void (*isr)(void*) = nullptr;                   ///< The handler of attachInterruptArg.
  void* arg = nullptr;                            ///< Its argument.
  int edge = 0;                                   ///< Its edge.
};

/// The whole chip.
struct Chip {
  Pad pads[49];                    ///< The pads.
  std::uint32_t live[8]{};         ///< The duty that each PWM channel shows.
  std::uint32_t next[8]{};         ///< The duty that it takes at its next period.
  bool apb = false;                ///< The clock of the PWM.
  bool service = false;            ///< The interrupt service exists.
  int entropy = 0;                 ///< 1 while the ADC feeds the random numbers.
  int adc_while_entropy = 0;       ///< Readings that were made while it did: must stay 0.
  int in_section = 0;              ///< Critical sections held now.
  int bad_calls = 0;               ///< Handlers that the core would have called without an argument, or detach without a service.
  std::uint32_t slept = 0;         ///< The milliseconds of all delays.
  // Switches of a test.
  int millivolts = 0;              ///< What a pin has.
  int raw = 0;                     ///< Its raw value, of 4095.
  bool calibrated = true;          ///< The chip has calibration data; without it the core reads 0 mV everywhere.
  int bits = 12;                   ///< What analogReadResolution set: analogRead scales to it.
  bool adc_fails = false;          ///< The core cannot make the pin an ADC input.
  bool wifi = false;               ///< Wi-Fi has ADC2.
  bool pin_fails = false;          ///< pinMode does nothing.
  bool service_fails = false;      ///< No interrupt service.
  bool hold_fails = false;         ///< The pad cannot be frozen.
  bool duty_stuck = false;         ///< The timer never takes a new duty over.
};

/// The chip of this test.
extern Chip chip;

/// The chip as after power on. The files of hw/arduino keep their own notes: use another pin in each test.
void reset();

/// The world puts level on an input: runs the handler as the core does when the edge fits.
void drive(std::uint32_t pin, int level);

/// The level that the pad shows now.
int shows(std::uint32_t pin);

/// Notes what every pad shows after a change: a frozen pad shows nothing new.
void look();

}  // namespace fake

#endif  // TPP_TESTS_ARDUINO_FAKE_HPP_
