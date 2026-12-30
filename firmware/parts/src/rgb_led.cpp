// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/src/rgb_led.cpp rgb_led.cpp: the RGB LED part. It calls tpp/hw.h
 * and nothing else. @ingroup fw_parts */
#include "tpp/firmware/parts/rgb_led.hpp"

namespace tpp::fw {

int32_t RgbLed::start() {
  return send(safe_colour());
}

int32_t RgbLed::make_safe() {
  stopped_ = true;
  return send(safe_colour());
}

int32_t RgbLed::show(Colour colour) {
  const int32_t rc = send(colour);
  if (rc == TPP_LINK_OK) {
    renew();
  }
  return rc;
}

int32_t RgbLed::show_frame(Colour colour) {
  return stopped_ ? TPP_LINK_E_BAD_STATE : send(colour);
}

void RgbLed::renew() {
  ++writes_;
  stopped_ = false;
}

int32_t RgbLed::send(Colour colour) {
  if (pin_ > 255u) {
    return last_ = TPP_LINK_E_INVALID_ARGUMENT;
  }
  last_ = tpp_hw_rgb_write(static_cast<std::uint8_t>(pin_), colour.red, colour.green,
                           colour.blue);
  if (last_ == TPP_LINK_OK) {
    shown_ = colour;
  }
  return last_;
}

}  // namespace tpp::fw
