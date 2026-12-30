// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/src/analog_sensor.cpp analog_sensor.cpp: the analog sensor part.
 * It calls tpp/hw_analog.h and nothing else. @ingroup fw_parts */
#include "tpp/firmware/parts/analog_sensor.hpp"

namespace tpp::fw {

int32_t AnalogSensor::start() {
  std::uint32_t mv = 0;
  return read(mv);
}

int32_t AnalogSensor::read(std::uint32_t& mv) {
  std::uint32_t got = 0;
  last_ = tpp_hw_adc_read_mv(pin_, &got);
  valid_ = last_ == TPP_LINK_OK;
  if (valid_) {
    mv = mv_ = got;
  }
  return last_;
}

}  // namespace tpp::fw
