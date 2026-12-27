// rgb_led.cpp: the RGB LED part. It calls tpp/hw.h and nothing else.
#include "tpp/firmware/rgb_led.hpp"

namespace tpp::fw {

int32_t RgbLed::start() { return set(safe_on_); }

int32_t RgbLed::set(bool on) {
  const std::uint8_t v = on ? kOnLevel : 0;
  if (pin_ > 255u) return last_ = TPP_LINK_E_INVALID_ARGUMENT;
  last_ = tpp_hw_rgb_write(static_cast<std::uint8_t>(pin_), v, v, v);
  if (last_ == TPP_LINK_OK) on_ = on;
  return last_;
}

}  // namespace tpp::fw
