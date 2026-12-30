// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/rgb.cpp rgb.cpp: tpp_hw_rgb_write on the simulated chip: it
 * remembers the last colour of each pin and logs every write in the order of the actions.
 * @ingroup fw_hw */
#include "state.hpp"

namespace tpp::fw::sim {

std::uint32_t rgb(std::uint32_t pin) {
  return pin < kPins && g_state.rgb_set[pin] ? g_state.rgb[pin] : 0;
}
bool rgb_written(std::uint32_t pin) {
  return pin < kPins && g_state.rgb_set[pin];
}

}  // namespace tpp::fw::sim

extern "C" int32_t tpp_hw_rgb_write(uint8_t pin, uint8_t red, uint8_t green,
                                    uint8_t blue) {
  using namespace tpp::fw::sim;
  State& s = g_state;
  if (pin >= kPins) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  const std::uint32_t colour = (static_cast<std::uint32_t>(red) << 16) |
                               (static_cast<std::uint32_t>(green) << 8) | blue;
  s.rgb[pin] = colour;
  s.rgb_set[pin] = true;
  if (s.count < kLogSize) {
    s.log[s.count] = Action{pin, static_cast<std::int32_t>(colour), 0, Kind::Rgb};
  }
  ++s.count;
  return TPP_LINK_OK;
}
