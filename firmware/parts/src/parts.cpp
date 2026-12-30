// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/src/parts.cpp parts.cpp: the LED and the button. They call
 * tpp/hw.h and nothing else. @ingroup fw_parts */
#include "tpp/firmware/parts/parts.hpp"

namespace tpp::fw {

int32_t Led::start() {
  last_ = tpp_hw_pin_setup(pin_, TPP_HW_PIN_OUTPUT, safe_);
  return last_;
}

int32_t Led::set(bool on) {
  const int32_t level = on ? on_level_ : 1 - on_level_;
  last_ = tpp_hw_pin_write(pin_, level);
  if (last_ == TPP_LINK_OK) {
    ++writes_;
  }
  return last_;
}

bool Led::at_safe() const {
  int32_t level = 0;
  return tpp_hw_pin_read(pin_, &level) == TPP_LINK_OK && level == safe_;
}

int32_t Led::end_hold() {
  return last_ = tpp_hw_pin_write(pin_, safe_);
}

bool Led::is_on() const {
  int32_t level = 0;
  return tpp_hw_pin_read(pin_, &level) == TPP_LINK_OK && level == on_level_;
}

int32_t Button::start() {
  const tpp_hw_pin_mode mode = pull_ == Pull::Up     ? TPP_HW_PIN_INPUT_PULL_UP
                               : pull_ == Pull::Down ? TPP_HW_PIN_INPUT_PULL_DOWN
                                                     : TPP_HW_PIN_INPUT;
  last_ = tpp_hw_pin_setup(pin_, mode, 0);
  if (last_ != TPP_LINK_OK) {
    return last_;
  }
  int32_t level = 0;
  last_ = tpp_hw_pin_read(pin_, &level);
  if (last_ == TPP_LINK_OK) {
    level_ = level;
  }
  return last_;
}

std::uint64_t Button::edge(std::uint64_t now) {
  return now + debounce_ms_;
}

bool Button::settle() {
  int32_t level = 0;
  last_ = tpp_hw_pin_read(pin_, &level);
  if (last_ != TPP_LINK_OK || level == level_) {
    return false;
  }
  level_ = level;
  return true;
}

}  // namespace tpp::fw
