// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/colour.hpp colour.hpp: one colour of
 * an RGB LED, as the three numbers that are sent to it. @ingroup fw_parts */
#ifndef TPP_FIRMWARE_COLOUR_HPP_
#define TPP_FIRMWARE_COLOUR_HPP_

#include <cstdint>

namespace tpp::fw {

/// A colour: how much light each of the three makes, 0 (dark) to 255. The amounts are of
/// light, not of what the eye sees: 64 looks about half as bright as 255. An LED at 255
/// is unpleasant on a desk; 20 to 60 is comfortable.
struct Colour {
  std::uint8_t red = 0;    ///< Red light.
  std::uint8_t green = 0;  ///< Green light.
  std::uint8_t blue = 0;   ///< Blue light.
  /// True when all three are the same. @return true when all three channels are the same
  constexpr bool operator==(const Colour&) const = default;
};

/// No light.
inline constexpr Colour kDark{};

/// The colour of a colour wheel, as a person chooses it: hue in degrees (0 red, 120
/// green, 240 blue; it goes round, so 360 is 0), saturation in percent (0 is white) and
/// brightness in percent. More than 100 percent is 100. full is what the strongest
/// channel gives at 100 percent. The numbers are what the eye sees and the light is their
/// square (gamma 2, as in Mix), so 50 percent looks half as bright and an orange looks
/// like the orange of a screen. A brightness over 0 is never dark: the strongest channel
/// gives at least 1. At a low brightness few levels are left, and near hues become the
/// same. @param hue the hue, in degrees @param saturation the saturation, 0 to 100
/// @param brightness the brightness, 0 to 100 @param full the value of a channel at full
/// light
/// @return the colour
constexpr Colour FromHsv(std::uint32_t hue, std::uint32_t saturation,
                         std::uint32_t brightness, std::uint8_t full = 255) {
  const std::uint32_t s = saturation < 100 ? saturation : 100;
  const std::uint32_t v = brightness < 100 ? brightness : 100;
  if (v == 0 || full == 0) {
    return kDark;
  }
  const std::uint32_t sector = hue % 360 / 60;
  const std::uint32_t past = hue % 60;  // degrees into the sector
  const auto light =
      [v,
       full](std::uint32_t part) {  // part of 6000 of the brightness, as the eye sees it
        const std::uint64_t seen = std::uint64_t{v} * part;  // at most 600000
        constexpr std::uint64_t kWhole = 600000ull * 600000ull;
        return static_cast<std::uint8_t>((seen * seen * full + kWhole / 2) / kWhole);
      };
  const std::uint8_t top = light(6000) != 0 ? light(6000) : std::uint8_t{1};
  const std::uint8_t least = light(6000 - 60 * s);
  const std::uint8_t falling = light(6000 - s * past);
  const std::uint8_t rising = light(6000 - s * (60 - past));
  switch (sector) {
    case 0:
      return {top, rising, least};
    case 1:
      return {falling, top, least};
    case 2:
      return {least, top, rising};
    case 3:
      return {least, falling, top};
    case 4:
      return {rising, least, top};
    default:
      return {top, least, falling};
  }
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_COLOUR_HPP_
