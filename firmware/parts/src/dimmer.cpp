// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/src/dimmer.cpp dimmer.cpp: the PWM output part. It calls
 * tpp/hw_analog.h and nothing else. @ingroup fw_parts */
#include "tpp/firmware/parts/dimmer.hpp"

namespace tpp::fw {

int32_t Dimmer::set(std::uint32_t value) {
  if (value > kFull) {
    return TPP_LINK_E_INVALID_ARGUMENT;  // the caller's mistake: status() stays, the part
                                         // is not faulty
  }
  const int32_t rc = apply(value);
  if (rc == TPP_LINK_OK) {
    ++writes_;
  }
  return rc;
}

int32_t Dimmer::apply(std::uint32_t value) {
  const std::uint32_t high =
      active_high_ ? value
                   : kFull - value;  // the share of the period that the pin is high
  last_ = ready_ ? tpp_hw_pwm_write(pin_, high) : TPP_LINK_E_BAD_STATE;
  if (last_ == TPP_LINK_E_BAD_STATE) {  // not a PWM output yet (first call), or the chip
                                        // started again under us: set it up, at this
                                        // value from the first period
    last_ = tpp_hw_pwm_setup(pin_, freq_hz_, high);
    ready_ = last_ == TPP_LINK_OK;
  }
  if (last_ == TPP_LINK_OK) {
    value_ = value;
  }
  return last_;
}

}  // namespace tpp::fw
