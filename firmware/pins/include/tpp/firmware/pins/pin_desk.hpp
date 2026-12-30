// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/include/tpp/firmware/pins/pin_desk.hpp pin_desk.hpp: the pins that
 * commands from outside set up: their mode, their safe level, how long an output holds,
 * and which inputs are watched. Every call goes through the pin rules first. No heap, no
 * clock: the time is a parameter. Not the pins of parts: those belong to the application.
 * @ingroup fw_pins */
#ifndef TPP_FIRMWARE_PIN_DESK_HPP_
#define TPP_FIRMWARE_PIN_DESK_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/firmware/common/ending.hpp"
#include "tpp/firmware/pins/pin_rules.hpp"
#include "tpp/hw.h"
#include "tpp/hw_analog.h"

namespace tpp::fw {

/// The pins that commands use.
class PinDesk {
 public:
  /// Pins that can be set up at once.
  static constexpr std::size_t kMaxPins = 24;
  /// The hold of a write that has none.
  static constexpr std::uint64_t kUntilNextWrite = UINT64_MAX;

  /// Says which pins may be used. Before the first command. @param rules the pin rules of
  /// the board
  void set_rules(const PinRules& rules) {
    rules_ = rules;
  }
  /// Sets pin up. An output starts at its safe level (0 or 1). A pin that was set up
  /// before is set up again and its watch ends; its PWM channel is free again. @param pin
  /// the pin number @param mode the mode @param safe the safe level of an output, 0 or 1
  /// @return how the command ended
  Ending setup(std::int32_t pin, tpp_hw_pin_mode mode, std::uint8_t safe);
  /// Makes pin an analog input, when the board's table gives it an ADC. @param pin the
  /// pin number @return how the command ended
  Ending setup_analog(std::int32_t pin);
  /// Makes pin a PWM output of hz, steady at its safe level (0 or 1), when the board's
  /// table gives it a PWM. It takes a channel, which the dimmers of the wiring share:
  /// with none free the answer says so and the pin stays as it was. @param pin the pin
  /// number @param hz the frequency, in Hz @param safe the safe level, 0 or 1 @return how
  /// the command ended
  Ending setup_pwm(std::int32_t pin, std::int32_t hz, std::uint8_t safe);
  /// Reads the voltage on an analog input into mv, 0 to 65535. @param pin the pin number
  /// @param mv receives the voltage, 0 to 65535 mV @return how the command ended
  Ending read_mv(std::int32_t pin, std::int32_t& mv) const;
  /// Sets how much of the period a PWM output is high, 0 to 1000 parts per thousand; it
  /// stays until the next write. @param pin the pin number @param permille the duty, 0 to
  /// 1000 @return how the command ended
  Ending write_pwm(std::int32_t pin, std::int32_t permille);
  /// Drives an output to level (0 or 1). After hold_ms it goes back to its safe level
  /// (expire does it); kUntilNextWrite keeps it there. @param pin the pin number
  /// @param level the level, 0 or 1 @param hold_ms how long it holds, or kUntilNextWrite
  /// @param now the time now, in ms @return how the command ended
  Ending write(std::int32_t pin, std::int32_t level, std::uint64_t hold_ms,
               std::uint64_t now);
  /// Reads the level of a pin that is set up into level. @param pin the pin number
  /// @param level receives the level @return how the command ended
  Ending read(std::int32_t pin, std::int32_t& level) const;
  /// Starts or stops the watch of an input: each change calls post(ctx, what | pin,
  /// level) from the interrupt. @param pin the pin number @param on true to start the
  /// watch, false to stop it @param what the what of each record @param post called from
  /// the interrupt @param ctx passed to post @return how the command ended
  Ending watch(std::int32_t pin, bool on, std::uint32_t what, tpp_hw_post_fn post,
               void* ctx);
  /// True while pin is watched. @param pin the pin number @return true while pin is
  /// watched
  bool watched(std::int32_t pin) const;
  /// Puts every output whose hold is over back at its safe level. Returns how many.
  /// @param now the time now, in ms @return how many outputs went back to their safe
  /// level
  std::uint32_t expire(std::uint64_t now);
  /// Puts every output at its safe level now.
  void make_safe();
  /// True when an output is not at its safe level. @return true when an output is not at
  /// its safe level
  bool away_from_safe() const;
  /// When the next hold ends (UINT64_MAX: none). @return when the next hold ends
  std::uint64_t next() const;

 private:
  /// What a pin that is set up does.
  enum class Use : std::uint8_t {
    Input,   ///< A digital input.
    Output,  ///< A digital output.
    Analog,  ///< An analog input.
    Pwm,     ///< A PWM output.
  };
  /// One pin that is set up.
  struct Row {
    std::int8_t pin = -1;   ///< The pin; -1 for a free row.
    Use use = Use::Input;   ///< What it does.
    bool watched = false;   ///< A watch is on.
    std::uint8_t safe = 0;  ///< The safe level of an output, a PWM output too.
    /// What it was driven to last: the level of an output, the parts per thousand of a
    /// PWM output.
    std::uint16_t level = 0;
    std::uint64_t until = UINT64_MAX;  ///< When the hold ends.
    /// True when the pin drives something: it has a safe level to go back to. @return
    /// true for an output and a PWM output
    bool drives() const {
      return pin >= 0 && (use == Use::Output || use == Use::Pwm);
    }
    /// The value of level when the pin is safe. @return the safe level, or
    /// TPP_HW_PWM_FULL for a PWM output that is safe when high
    std::uint16_t home() const {
      return static_cast<std::uint16_t>(use == Use::Pwm && safe != 0 ? TPP_HW_PWM_FULL
                                                                     : safe);
    }
  };
  /// The row of pin, or null. @param pin the pin @return its row, or null
  const Row* find(std::int32_t pin) const;
  /// The row of pin, or null, to change. @param pin the pin @return its row, or null
  Row* find(std::int32_t pin) {
    return const_cast<Row*>(static_cast<const PinDesk*>(this)->find(pin));
  }
  /// The row of pin, else a free one, else null. @param pin the pin @return the row, or
  /// null
  Row* place(std::int32_t pin);
  /// Gives the chip a digital mode for pin and frees what the pin had: its watch and its
  /// PWM channel. A refusal leaves an output safe, and another pin not set up.
  /// @param row the row of the pin @param pin the pin @param mode the digital mode
  /// @param safe the safe level of an output @return Ok, or why the chip refused
  static Ending change(Row& row, std::int32_t pin, tpp_hw_pin_mode mode,
                       std::uint8_t safe);
  /// Drives an output to its safe level. @param row the row of the pin
  static void safe(Row& row);
  PinRules rules_;      ///< Which pins may be used.
  Row rows_[kMaxPins];  ///< The pins that are set up.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PIN_DESK_HPP_
