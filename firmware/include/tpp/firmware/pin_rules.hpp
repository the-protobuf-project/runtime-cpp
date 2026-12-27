// pin_rules.hpp: which pins a command from outside may reach. Three lists decide: the pin table of the board, the wiring of the project, and the switch "pins: open".
// It is checked on the device for every pin command, because the build check can be skipped and Link does not say who the peer is.
#ifndef TPP_FIRMWARE_PIN_RULES_HPP_
#define TPP_FIRMWARE_PIN_RULES_HPP_

#include <cstdint>
#include <span>

#include "tpp/firmware/wiring.hpp"

namespace tpp::fw {

/// The pin table of a board as two sets, one bit for each pin (bit 0 is pin 0). A generator writes it from boards/NAME/pins.yaml.
struct BoardPins {
  std::uint64_t exist = 0;    ///< The pins that the chip has.
  std::uint64_t refused = 0;  ///< The pins that the board needs for itself (flash, USB, Link's own line, the console, boot pins): no command reaches them.
};

/// What the rules say about one pin.
enum class PinVerdict : std::uint8_t {
  Allowed,    ///< A command may use it.
  NoSuchPin,  ///< The chip has no such pin.
  Board,      ///< The board needs it for itself.
  Wired,      ///< It belongs to a part of the wiring: only the application uses it.
  Closed,     ///< It is free, and the project does not say "pins: open".
};

/// The three lists together. With none given, every pin is NoSuchPin.
class PinRules {
 public:
  /// No pins at all.
  constexpr PinRules() = default;
  /// The rules of a board, a wiring table and the switch "pins: open".
  PinRules(const BoardPins& board, std::span<const Wire> wiring, bool open);
  /// What the rules say about pin; any number may be asked.
  PinVerdict check(std::int32_t pin) const;

 private:
  BoardPins board_;           ///< The board's table.
  std::uint64_t wired_ = 0;   ///< The pins of the wiring.
  bool open_ = false;         ///< "pins: open".
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PIN_RULES_HPP_
