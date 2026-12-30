// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/analog_sensor.hpp analog_sensor.hpp: a
 * sensor that gives a voltage on one ADC pin (a potentiometer, a light or temperature
 * sensor with an analog output), read in millivolts. It talks to the chip only through
 * tpp_hw_adc_read_mv (tpp/hw_analog.h). It drives nothing, so its safe state is "no
 * reading": valid() is false until a read worked and after one failed. @ingroup fw_parts
 */
#ifndef TPP_FIRMWARE_ANALOG_SENSOR_HPP_
#define TPP_FIRMWARE_ANALOG_SENSOR_HPP_

#include <cstdint>

#include "tpp/firmware/parts/parts.hpp"
#include "tpp/hw_analog.h"

namespace tpp::fw {

/// One ADC pin, read on demand. A pin with no ADC is refused when the project is built
/// (the pin table of the board); the hw refuses it too, and then start() fails.
class AnalogSensor final : public Part {
 public:
  /// A sensor on the pin of wire (role Sensor). The wire's levels and safe value mean
  /// nothing to a sensor. @param wire the wiring of the part
  constexpr explicit AnalogSensor(const Wire& wire) : pin_(wire.pin) {}
  /// Reads once, to prove that the pin has an ADC; 0 or a negative Link code. A part that
  /// fails is faulty and the device goes on. @return TPP_LINK_OK, or an error code as
  /// above
  int32_t start() override;
  /// Reads the voltage now into mv, in millivolts; 0 or the code of the hw. A refusal
  /// leaves mv and the last good reading as they were and makes valid() false. @param mv
  /// receives the voltage, in millivolts @return 0, or the code of the hw
  int32_t read(std::uint32_t& mv);
  /// The last good reading, in millivolts (0 before the first). @return the last good
  /// reading, in millivolts (0 before the first)
  std::uint32_t last_mv() const {
    return mv_;
  }
  /// True when the last read worked. @return true when the last read worked
  bool valid() const {
    return valid_;
  }
  /// The result of the last hw call of this part: 0 or a negative Link code. @return 0,
  /// or a negative Link code
  int32_t status() const {
    return last_;
  }
  /// The pin, for the tests and for the wiring table. @return the pin
  std::uint32_t pin() const {
    return pin_;
  }

 private:
  std::uint32_t pin_;     ///< The ADC pin.
  std::uint32_t mv_ = 0;  ///< The last good reading.
  bool valid_ = false;    ///< The last read worked.
  int32_t last_ = 0;      ///< The last hw result.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_ANALOG_SENSOR_HPP_
