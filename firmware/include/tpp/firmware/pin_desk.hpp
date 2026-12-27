// pin_desk.hpp: the pins that commands from outside set up: their mode, their safe level, how long an output holds, and which inputs are watched. Every call goes
// through the pin rules first. No heap, no clock: the time is a parameter. Not the pins of parts: those belong to the application.
#ifndef TPP_FIRMWARE_PIN_DESK_HPP_
#define TPP_FIRMWARE_PIN_DESK_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/firmware/pin_rules.hpp"
#include "tpp/hw.h"

namespace tpp::fw {

/// How a command ended: a number of google.rpc.Code and, when it is not 0, a reason of at most 24 bytes for a person.
struct Ending {
  std::uint8_t code = 0;   ///< 0 is OK.
  const char* text = "";   ///< Why not, a constant of the program.
  /// True when the command did its job.
  constexpr bool ok() const { return code == 0; }
};

/// The numbers of google.rpc.Code that the commands use.
namespace code {
inline constexpr std::uint8_t kInvalidArgument = 3;     ///< The command makes no sense.
inline constexpr std::uint8_t kPermissionDenied = 7;    ///< The pin, or the way the command came, is not allowed.
inline constexpr std::uint8_t kResourceExhausted = 8;   ///< No room for one more pin.
inline constexpr std::uint8_t kFailedPrecondition = 9;  ///< The pin is not set up for that.
inline constexpr std::uint8_t kOutOfRange = 11;         ///< The number is outside its range.
inline constexpr std::uint8_t kUnimplemented = 12;      ///< The device cannot do it, or not in this state.
inline constexpr std::uint8_t kInternal = 13;           ///< The hardware failed.
}  // namespace code

/// The pins that commands use.
class PinDesk {
 public:
  static constexpr std::size_t kMaxPins = 24;                   ///< Pins that can be set up at once.
  static constexpr std::uint64_t kUntilNextWrite = UINT64_MAX;  ///< The hold of a write that has none.

  /// Says which pins may be used. Before the first command.
  void set_rules(const PinRules& rules) { rules_ = rules; }
  /// Sets pin up. An output starts at its safe level (0 or 1). A pin that was set up before is set up again and its watch ends.
  Ending setup(std::int32_t pin, tpp_hw_pin_mode mode, std::uint8_t safe);
  /// Drives an output to level (0 or 1). After hold_ms it goes back to its safe level (expire does it); kUntilNextWrite keeps it there.
  Ending write(std::int32_t pin, std::int32_t level, std::uint64_t hold_ms, std::uint64_t now);
  /// Reads the level of a pin that is set up into level.
  Ending read(std::int32_t pin, std::int32_t& level) const;
  /// Starts or stops the watch of an input: each change calls post(ctx, what | pin, level) from the interrupt.
  Ending watch(std::int32_t pin, bool on, std::uint32_t what, tpp_hw_post_fn post, void* ctx);
  /// True while pin is watched.
  bool watched(std::int32_t pin) const;
  /// Puts every output whose hold is over back at its safe level. Returns how many.
  std::uint32_t expire(std::uint64_t now);
  /// Puts every output at its safe level now.
  void make_safe();
  /// True when an output is not at its safe level.
  bool away_from_safe() const;
  /// When the next hold ends (UINT64_MAX: none).
  std::uint64_t next() const;

 private:
  /// One pin that is set up.
  struct Row {
    std::int8_t pin = -1;          ///< The pin; -1 for a free row.
    bool output = false;           ///< An output, else an input.
    bool watched = false;          ///< A watch is on.
    std::uint8_t safe = 0;         ///< The safe level of an output.
    std::uint8_t level = 0;        ///< The level an output was driven to last.
    std::uint64_t until = UINT64_MAX;  ///< When the hold ends.
  };
  /// The row of pin, or null.
  const Row* find(std::int32_t pin) const;
  /// The row of pin, or null, to change.
  Row* find(std::int32_t pin) { return const_cast<Row*>(static_cast<const PinDesk*>(this)->find(pin)); }
  /// Drives an output to its safe level.
  static void safe(Row& row);
  PinRules rules_;      ///< Which pins may be used.
  Row rows_[kMaxPins];  ///< The pins that are set up.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PIN_DESK_HPP_
