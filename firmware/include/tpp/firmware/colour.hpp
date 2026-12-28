// colour.hpp: one colour of an RGB LED, as the three numbers that are sent to it.
#ifndef TPP_FIRMWARE_COLOUR_HPP_
#define TPP_FIRMWARE_COLOUR_HPP_

#include <cstdint>

namespace tpp::fw {

/// A colour: how much light each of the three makes, 0 (dark) to 255. The amounts are of light, not of what the eye sees: 64 looks about half as bright as 255. An
/// LED at 255 is unpleasant on a desk; 20 to 60 is comfortable.
struct Colour {
  std::uint8_t red = 0;    ///< Red light.
  std::uint8_t green = 0;  ///< Green light.
  std::uint8_t blue = 0;   ///< Blue light.
  /// True when all three are the same.
  constexpr bool operator==(const Colour&) const = default;
};

/// No light.
inline constexpr Colour kDark{};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_COLOUR_HPP_
