// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/pins.cpp
 * tpp_hw_pin_setup, tpp_hw_pin_write and tpp_hw_pin_read over the Arduino API: pinMode,
 * digitalWrite, digitalRead. Compiled for the ESP32-S3, never run on a board.
 *
 * The first level of an output is not digitalWrite's to give on this core: esp32.c has
 * the reason. So the level goes into the output register, then pinMode makes the pad an
 * output, and from its first moment the pad shows that level. When a PWM had the pad,
 * pinMode takes it away in the same way: straight to the level of the register. What a
 * pad shows between the reset and the first setup is said in hw/esp-idf/pins.c and is the
 * same here: the resistor of the board decides it.
 * @ingroup fw_hw */
#include <Arduino.h>

#include <cstdint>

extern "C" {
#include "internal.h"
}
#include "esp32.h"

namespace {

/// What each pin was set up as (TPP_IDF_PIN_MODE); read with acquire and written with
/// release, because an interrupt may call tpp_hw_pin_write.
std::uint32_t s_mode[TPP_IDF_PINS];

/// The mode of the Arduino API for a mode of tpp/hw.h; 0, which is none, for a number
/// that is no mode. @param mode the mode of tpp/hw.h @return the mode of Arduino, or 0
std::uint8_t arduino_mode(tpp_hw_pin_mode mode) {
  switch (mode) {
    case TPP_HW_PIN_INPUT:
      return INPUT;
    case TPP_HW_PIN_INPUT_PULL_UP:
      return INPUT_PULLUP;
    case TPP_HW_PIN_INPUT_PULL_DOWN:
      return INPUT_PULLDOWN;
    case TPP_HW_PIN_OUTPUT:
      return OUTPUT;  // the core keeps the input buffer on, so a read gives what the pad
                      // shows
    case TPP_HW_PIN_OUTPUT_OPEN_DRAIN:
      return OUTPUT_OPEN_DRAIN;
    default:
      return 0;
  }
}

}  // namespace

extern "C" {

uint32_t tpp_idf_pin_mode(uint32_t pin) {
  return pin < TPP_IDF_PINS ? __atomic_load_n(&s_mode[pin], __ATOMIC_ACQUIRE)
                            : TPP_IDF_PIN_UNSET;
}

int tpp_idf_pin_is_input(uint32_t pin) {
  const uint32_t m = tpp_idf_pin_mode(pin);
  return m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT) ||
         m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT_PULL_UP) ||
         m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT_PULL_DOWN);
}

int tpp_idf_pin_is_output(uint32_t pin) {
  const uint32_t m = tpp_idf_pin_mode(pin);
  return m == TPP_IDF_PIN_MODE(TPP_HW_PIN_OUTPUT) ||
         m == TPP_IDF_PIN_MODE(TPP_HW_PIN_OUTPUT_OPEN_DRAIN);
}

/** tpp_hw_pin_setup over pinMode: see tpp/hw.h. The pins of the flash, of USB and of
 * Link's line exist and are taken here; the board's pin table refuses them. */
int32_t tpp_hw_pin_setup(uint32_t pin, tpp_hw_pin_mode mode, int32_t start_level) {
  const std::uint8_t how = arduino_mode(mode);
  const bool output = mode == TPP_HW_PIN_OUTPUT || mode == TPP_HW_PIN_OUTPUT_OPEN_DRAIN;
  if (how == 0 || !tpp_idf_pin_valid(pin) ||
      (output && start_level != 0 && start_level != 1)) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  tpp_idf_watch_stop(pin);  // a new setup ends the watch of the old one
  if (output) {
    tpp_hw_arduino_level(pin, start_level);
  }
  pinMode(static_cast<std::uint8_t>(pin), how);
  if (tpp_hw_arduino_pin_use(pin) != TPP_HW_ARDUINO_GPIO) {
    return TPP_LINK_E_IO;  // pinMode answers nothing
  }
  tpp_hw_arduino_release(
      pin);  // a restart in the middle of tpp_hw_pwm_setup leaves the pad frozen
  __atomic_store_n(&s_mode[pin], TPP_IDF_PIN_MODE(mode), __ATOMIC_RELEASE);
  return TPP_LINK_OK;
}

/** tpp_hw_pin_write over digitalWrite: see tpp/hw.h. On a pad that a PWM has now, the
 * level is what the pad shows after the PWM. */
int32_t tpp_hw_pin_write(uint32_t pin, int32_t level) {
  if (!tpp_idf_pin_valid(pin) || (level != 0 && level != 1)) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (!tpp_idf_pin_is_output(pin)) {
    return TPP_LINK_E_BAD_STATE;
  }
  if (tpp_hw_arduino_pin_use(pin) == TPP_HW_ARDUINO_GPIO) {
    digitalWrite(static_cast<std::uint8_t>(pin), level != 0 ? HIGH : LOW);
  } else {
    tpp_hw_arduino_level(pin, level);  // digitalWrite would do nothing
  }
  return TPP_LINK_OK;
}

/** tpp_hw_pin_read over digitalRead: see tpp/hw.h. */
int32_t tpp_hw_pin_read(uint32_t pin, int32_t* level) {
  if (!tpp_idf_pin_valid(pin) || level == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  *level = digitalRead(static_cast<std::uint8_t>(pin)) != LOW ? 1 : 0;
  return TPP_LINK_OK;
}

}  // extern "C"
