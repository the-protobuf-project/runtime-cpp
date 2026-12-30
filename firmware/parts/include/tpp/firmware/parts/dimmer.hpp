// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/dimmer.hpp dimmer.hpp: one PWM output,
 * set from 0 to 1000 per mille: a dimmed lamp, or the enable pin of a motor driver. It
 * talks to the chip only through tpp_hw_pwm_setup and tpp_hw_pwm_write (tpp/hw_analog.h).
 * The safe value is the one of its line of the wiring: wire.safe is the level of the pin,
 * so "the on level" is 1000 and the other is 0. @ingroup fw_parts */
#ifndef TPP_FIRMWARE_DIMMER_HPP_
#define TPP_FIRMWARE_DIMMER_HPP_

#include <cstdint>

#include "tpp/firmware/parts/parts.hpp"
#include "tpp/hw_analog.h"

namespace tpp::fw {

/// A PWM output. The value is the "on" amount, 0 (off) to 1000 (fully on), whatever the
/// active level: an active-low part has its pin high for 1000 - value. A motor driver
/// whose enable pin is active high is a Dimmer with its own, higher, frequency (most are
/// quiet above 20 kHz); its safe value is off, and it needs the link.
class Dimmer final : public Part {
 public:
  /// The most the value can be.
  static constexpr std::uint32_t kFull = TPP_HW_PWM_FULL;
  /// A part on the pin of wire at freq_hz; wire.safe and wire.active give the safe value,
  /// wire.needs_link says whether it goes there after a lost link. @param wire the wiring
  /// of the part @param freq_hz the PWM frequency, in Hz
  constexpr explicit Dimmer(const Wire& wire, std::uint32_t freq_hz = 1000)
      : pin_(wire.pin),
        freq_hz_(freq_hz),
        active_high_(wire.active == Active::High),
        safe_(wire.safe == (wire.active == Active::High ? 1 : 0) ? kFull : 0),
        needs_link_(wire.needs_link),
        max_hold_ms_(wire.max_hold_ms),
        value_(safe_) {}
  /// Makes the pin a PWM output at the safe value, in one action; 0 or a negative Link
  /// code. A part that fails is faulty and the device goes on. @return TPP_LINK_OK, or an
  /// error code as above
  int32_t start() override {
    return apply(safe_);
  }
  /// Sets the safe value (also before start()); 0 or a negative Link code. @return
  /// TPP_LINK_OK, or an error code as above
  int32_t make_safe() override {
    return apply(safe_);
  }
  /// True when it needs the link and is not at its safe value. @return true when it needs
  /// the link and is not at its safe value
  bool away_from_safe() const override {
    return needs_link_ && value_ != safe_;
  }
  /// What its line of the wiring says. @return true when its line of the wiring says it
  /// needs the link
  bool needs_link() const override {
    return needs_link_;
  }
  /// What its line of the wiring says. @return the longest hold its line of the wiring
  /// gives, in ms
  std::uint32_t max_hold_ms() const override {
    return max_hold_ms_;
  }
  /// The calls of set() that worked. @return the calls of set() that worked
  std::uint32_t writes() const override {
    return writes_;
  }
  /// True when it is at its safe value and the chip took the last write. @return true
  /// when it is at its safe value and the chip took the last write
  bool at_safe() const override {
    return value_ == safe_ && last_ == 0;
  }
  /// Sets the value, 0 to kFull; 0 or the code of the hw. More than kFull is
  /// InvalidArgument, the value and status() stay; after a refusal of the hw the value
  /// stays and status() says it. @param value the value, 0 to kFull @return 0, or the
  /// code of the hw
  int32_t set(std::uint32_t value);
  /// The value that was set last and worked (the safe value before that). @return the
  /// value that was set last and worked (the safe value before that)
  std::uint32_t value() const {
    return value_;
  }
  /// The safe value, 0 or kFull. @return the safe value, 0 or kFull
  std::uint32_t safe_value() const {
    return safe_;
  }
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
  /// Gives the pin the value: a write, or a setup when the pin is not a PWM output yet.
  /// @param value the value @return the code of the chip
  int32_t apply(std::uint32_t value);

  std::uint32_t pin_;          ///< The pin.
  std::uint32_t freq_hz_;      ///< The PWM frequency.
  bool active_high_;           ///< A high pin means on.
  std::uint32_t safe_;         ///< The safe value, 0 or kFull.
  bool needs_link_;            ///< It goes to its safe value after a lost link.
  std::uint32_t max_hold_ms_;  ///< The hold time, 0 for no limit.
  std::uint32_t writes_ = 0;   ///< Writes of the application that worked.
  std::uint32_t value_;        ///< The value now.
  bool ready_ = false;         ///< The pin is a PWM output.
  int32_t last_ = 0;           ///< The last hw result.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_DIMMER_HPP_
