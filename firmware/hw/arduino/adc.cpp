// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/adc.cpp
 * tpp_hw_adc_read_mv over analogReadMilliVolts. Compiled for the ESP32-S3, never run on a
 * board.
 *
 * The sketch may read other pins with analogRead: the core shares its ADC units, and so
 * this file goes through it and not through hw/esp-idf/analog.c, which would want a unit
 * for itself. The price: analogReadMilliVolts answers 0 for every failure. A 0 is
 * therefore looked at again: a pad that the core did not make an ADC input is IO, and so
 * is a chip whose readings cannot be turned into millivolts (no calibration data); ADC2
 * while Wi-Fi is on is BUSY, also when the voltage really is 0. The raw number of
 * analogRead is no help, as it is scaled by the sketch's analogReadResolution, which
 * cannot be asked. Not told from 0 mV: a conversion that fails while the sketch runs
 * analogContinuous on the same unit. The range (12 dB, about 0 to
 * 3100 mV) is the core's default: a sketch that calls analogSetAttenuation changes it
 * here too. The ADC is also the source of the random numbers of Link's nonce
 * (hw/esp-idf/entropy.c), which ESP-IDF wants stopped while the ADC is used. A sketch
 * that calls analogRead itself must do the same: tpp_board_entropy_disable() before,
 * tpp_board_entropy_enable() after (board.h of Link).
 * @ingroup fw_hw */
#include <Arduino.h>

#include <cstdint>

#include "esp32.h"
#include "tpp/hw_analog.h"

extern "C" {
#include "internal.h"
}

namespace {

/// One reading of pin, which has an ADC. @param pin the pin @param mv receives the
/// millivolts @return TPP_LINK_OK, BUSY when Wi-Fi has ADC2, or IO
std::int32_t read_mv(std::uint8_t pin, std::uint32_t& mv) {
  const std::int32_t got = static_cast<std::int32_t>(analogReadMilliVolts(pin));
  if (tpp_hw_arduino_pin_use(pin) != TPP_HW_ARDUINO_ADC) {
    return TPP_LINK_E_IO;
  }
  if (got <= 0) {
    if (tpp_hw_arduino_adc_taken(pin)) {
      return TPP_LINK_E_BUSY;
    }
    if (!tpp_hw_arduino_adc_calibrated(pin)) {
      return TPP_LINK_E_IO;
    }
  }
  mv = got > 0 ? static_cast<std::uint32_t>(got) : 0u;
  return TPP_LINK_OK;
}

}  // namespace

/** tpp_hw_adc_read_mv over analogReadMilliVolts: see tpp/hw_analog.h. */
extern "C" int32_t tpp_hw_adc_read_mv(uint32_t pin, uint32_t* mv) {
  if (!tpp_idf_pin_valid(pin) || mv == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  const auto at = static_cast<std::uint8_t>(pin);
  if (digitalPinToAnalogChannel(at) < 0) {
    return TPP_LINK_E_UNSUPPORTED;
  }
  tpp_idf_entropy_pause();
  const std::int32_t rc = read_mv(at, *mv);
  tpp_idf_entropy_resume();
  return rc;
}
