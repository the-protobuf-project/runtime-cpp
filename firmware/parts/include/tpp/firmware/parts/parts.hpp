// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/parts.hpp parts.hpp: the parts the
 * owner can wire to a chip. A part is the code for one thing on a pin: an LED, a button.
 * A part talks to the chip only through tpp/hw.h and knows no runner and no Link: the
 * runner starts it and, for a button, gives it the times of the edges. @ingroup fw_parts
 */
#ifndef TPP_FIRMWARE_PARTS_HPP_
#define TPP_FIRMWARE_PARTS_HPP_

#include <cstdint>

#include "tpp/firmware/parts/wiring.hpp"
#include "tpp/hw.h"

namespace tpp::fw {

/// What every part has: the runner calls start() once, in Check, after Boot has put every
/// output at its safe level.
class Part {
 public:
  /// Sets the part up; 0 or a negative Link code. A part that fails is faulty and the
  /// device goes on (it must stay reachable to say so). @return 0, or a negative Link
  /// code
  virtual int32_t start() = 0;
  /// Puts the part at its safe state now, before start() too. Only for a part whose safe
  /// state is more than the level of its pin (an RGB LED must be sent "dark"); for the
  /// others the runner sets the level of the wiring itself, so the default does nothing.
  /// 0 or a negative Link code. @return 0, or a negative Link code
  virtual int32_t make_safe() {
    return 0;
  }
  /// True when such a part must go to its safe state after a lost link and is not there
  /// now. @return true when such a part must go to its safe state after a lost link and
  /// is not there now
  virtual bool away_from_safe() const {
    return false;
  }
  /// True when such a part must go to its safe state after a lost link (needs_link of its
  /// line of the wiring). @return true when such a part must go to its safe state after a
  /// lost link (needs_link of its line of the wiring)
  virtual bool needs_link() const {
    return false;
  }
  /// The longest time in ms that the part may be away from its safe level without a new
  /// write of the application (its line of the wiring); 0: no limit. @return the longest
  /// hold, in ms
  virtual std::uint32_t max_hold_ms() const {
    return 0;
  }
  /// How many writes of the application worked. A write of the same value counts; a
  /// refused one does not, and neither does what the library writes by itself. @return
  /// how many writes of the application worked
  virtual std::uint32_t writes() const {
    return 0;
  }
  /// True when the part is known to be at its safe level now, whether it needs the link
  /// or not. @return true when the part is known to be at its safe level now, whether it
  /// needs the link or not
  virtual bool at_safe() const {
    return true;
  }
  /// The hold time is over: puts the part at its safe level; 0 or a negative Link code.
  /// @return 0, or the code of the hw
  virtual int32_t end_hold() {
    return make_safe();
  }

 protected:
  /// Parts are not deleted through this type.
  ~Part() = default;
};

/// An LED, or any output with two states, on one GPIO: active high or low, and a safe
/// level that comes from its line of the wiring.
class Led final : public Part {
 public:
  /// A part on the pin of wire; wire.active says which level lights it. The safe level is
  /// wire.safe: it may be on or off. @param wire the wiring of the part
  constexpr explicit Led(const Wire& wire)
      : pin_(wire.pin),
        max_hold_ms_(wire.max_hold_ms),
        safe_(wire.safe),
        on_level_(wire.active == Active::High ? 1 : 0) {}
  /// Makes the pin an output at the safe level, in one action (tpp_hw_pin_setup). @return
  /// 0, or a negative Link code
  int32_t start() override;
  /// Switches the part on or off; 0 or the code of the hw. A refusal shows in status()
  /// and leaves the pin as it was. @param on true to switch it on @return 0, or the code
  /// of the hw
  int32_t set(bool on);
  /// What its line of the wiring says. @return the longest hold, in ms
  std::uint32_t max_hold_ms() const override {
    return max_hold_ms_;
  }
  /// The calls of set() that worked. @return the calls of set() that worked
  std::uint32_t writes() const override {
    return writes_;
  }
  /// True when the pin is at the safe level (read back from the chip; false when it
  /// cannot be read). @return true when the pin is at the safe level
  bool at_safe() const override;
  /// Writes the safe level; 0 or the code of the hw. @return 0, or the code of the hw
  int32_t end_hold() override;
  /// True when the pin is at the on level now (read back from the chip; false when it
  /// cannot be read). @return true when the pin is at the on level now
  bool is_on() const;
  /// The result of the last hw call of this part: 0 or a negative Link code. @return 0,
  /// or a negative Link code
  int32_t status() const {
    return last_;
  }
  /// The pin, for the tests and for the wiring table. @return the pin
  std::uint32_t pin() const {
    return pin_;
  }

 private:
  std::uint32_t pin_;          ///< The pin.
  std::uint32_t max_hold_ms_;  ///< The hold time, 0 for no limit.
  std::uint32_t writes_ = 0;   ///< Writes of the application that worked.
  std::uint8_t safe_;          ///< The level at start.
  std::int32_t on_level_;      ///< The level that lights the part.
  int32_t last_ = 0;           ///< The last hw result.
};

/// An input with a pull, debounced: an edge restarts a settling time, and when it ends
/// the pin is read and that level is the state. The runner calls edge() when the hw posts
/// a change and settle() from an alarm (Runner::watch does both).
class Button final : public Part {
 public:
  /// Which pull the pin has inside the chip.
  enum class Pull : std::uint8_t {
    None, /**< no pull */
    Up,   /**< a pull-up */
    Down  /**< a pull-down */
  };
  /// A button on the pin of wire; wire.active says which level means pressed (a button to
  /// ground with a pull-up is Low); debounce_ms is the settling time. @param wire the
  /// wiring of the part @param pull the pull inside the chip @param debounce_ms the
  /// settling time, in ms
  constexpr Button(const Wire& wire, Pull pull, std::uint32_t debounce_ms = 30)
      : pin_(wire.pin),
        pull_(pull),
        pressed_(wire.active == Active::High ? 1 : 0),
        debounce_ms_(debounce_ms) {}
  /// A button with the pull that holds the pin at the level of "not pressed": up for an
  /// active-low button (to ground), down for an active-high one. @param wire the wiring
  /// of the part
  constexpr explicit Button(const Wire& wire)
      : Button(wire, wire.active == Active::Low ? Pull::Up : Pull::Down) {}
  /// Makes the pin an input with its pull and takes the level it has as the state.
  /// @return 0, or a negative Link code
  int32_t start() override;
  /// An edge was seen at time now: the settling time starts again. Returns when the pin
  /// must be looked at (now + debounce_ms). @param now the time now, in ms @return when
  /// the pin must be looked at: now + debounce_ms
  std::uint64_t edge(std::uint64_t now);
  /// The settling time is over: reads the pin. True when the debounced state changed.
  /// @return true when the debounced state changed
  bool settle();
  /// True while the button is pressed (the debounced state). @return true while the
  /// button is pressed (the debounced state)
  bool pressed() const {
    return level_ == pressed_;
  }
  /// The pin, for the runner. @return the pin
  std::uint32_t pin() const {
    return pin_;
  }
  /// The result of the last hw call of this part: 0 or a negative Link code. @return 0,
  /// or a negative Link code
  int32_t status() const {
    return last_;
  }

 private:
  std::uint32_t pin_;          ///< The pin.
  Pull pull_;                  ///< The pull.
  std::int32_t pressed_;       ///< The level that means pressed.
  std::uint32_t debounce_ms_;  ///< The settling time.
  std::int32_t level_ = -1;    ///< The debounced level (-1 before start).
  int32_t last_ = 0;           ///< The last hw result.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PARTS_HPP_
