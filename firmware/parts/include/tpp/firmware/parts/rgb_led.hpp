// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/rgb_led.hpp rgb_led.hpp: the
 * addressable RGB LED (WS2812 type) that many ESP32-S3 boards have in place of a plain
 * LED, on one data pin. It has the calls of Led, so the application code does not change:
 * set(bool) and is_on(). On is a soft white, off is dark; show(Colour) shows any other
 * colour. It talks to the chip only through tpp_hw_rgb_write (tpp/hw.h).
 * @ingroup fw_parts */
#ifndef TPP_FIRMWARE_RGB_LED_HPP_
#define TPP_FIRMWARE_RGB_LED_HPP_

#include <cstdint>

#include "tpp/firmware/parts/colour.hpp"
#include "tpp/firmware/parts/parts.hpp"

namespace tpp::fw {

/// An RGB LED on one data pin. A level on the pin cannot switch it off: it shows its last
/// colour until another is sent, over a restart of the chip too. So the runner calls
/// make_safe() in Boot, before a restart and after a lost link: it sends the safe colour
/// (dark, unless wire.safe is the on level of the wire).
class RgbLed final : public Part {
 public:
  /// The level of each colour channel for "on": a soft white, because full brightness is
  /// unpleasant.
  static constexpr std::uint8_t kOnLevel = 16;
  /// The colour of "on".
  static constexpr Colour kSoftWhite{kOnLevel, kOnLevel, kOnLevel};
  /// A part on the data pin of wire; wire.safe says whether the first colour is on (the
  /// on level) or dark (the other). @param wire the wiring of the part
  constexpr explicit RgbLed(const Wire& wire)
      : pin_(wire.pin),
        safe_on_(wire.safe == (wire.active == Active::High ? 1 : 0)),
        needs_link_(wire.needs_link),
        max_hold_ms_(wire.max_hold_ms) {}
  /// Writes the safe colour; 0 or a negative Link code. A part that fails is faulty and
  /// the device goes on. @return 0, or a negative Link code
  int32_t start() override;
  /// Sends the safe colour and ends what a Glow was showing (stopped()); 0 or a negative
  /// Link code. @return 0, or a negative Link code
  int32_t make_safe() override;
  /// True when it needs the link and does not show the safe colour. @return true when it
  /// needs the link and does not show the safe colour
  bool away_from_safe() const override {
    return needs_link_ && shown_ != safe_colour();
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
  /// The calls of set() and show() that worked, and those of renew(). @return the calls
  /// of set() and show() that worked, and those of renew()
  std::uint32_t writes() const override {
    return writes_;
  }
  /// True when it shows the safe colour and the chip took the last write. @return true
  /// when it shows the safe colour and the chip took the last write
  bool at_safe() const override {
    return shown_ == safe_colour() && last_ == 0;
  }
  /// Shows the soft white (true) or dark (false); 0 or the code of the hw. A refusal
  /// shows in status() and leaves the state as it was. @param on true for the soft white,
  /// false for dark @return 0, or the code of the hw
  int32_t set(bool on) {
    return show(on ? kSoftWhite : kDark);
  }
  /// Shows a colour; 0 or the code of the hw. A refusal shows in status() and leaves the
  /// state as it was. It returns when the LED has the colour: on the ESP32-S3 about 0.33
  /// ms (24 bits of 1.2 us, then the 300 us that latch them), CALCULATED from
  /// hw/esp-idf/rgb.c, not measured on a board; 40 calls a second then keep the runner's
  /// task for 13 ms of each second (1.3 %). A transfer that hangs is given up after 50
  /// ms. @param colour the colour @return 0, or the code of the hw
  int32_t show(Colour colour);
  /// Shows one colour of a change that the application asked for earlier (Glow): no new
  /// write, so the hold time goes on. BadState, and nothing is sent, when stopped().
  /// @param colour the colour of the frame @return 0, BadState, or the code of the hw
  int32_t show_frame(Colour colour);
  /// The application asked for a change that show_frame() will show (Glow): a new write,
  /// which starts the hold time again and ends stopped().
  void renew();
  /// True after the library made the part safe (a lost link, the end of the hold time, a
  /// restart), until the application writes again. @return true after the library made
  /// the part safe (a lost link, the end of the hold time, a restart), until the
  /// application writes again
  bool stopped() const {
    return stopped_;
  }
  /// The last colour that was written. @return the last colour that was written
  Colour colour() const {
    return shown_;
  }
  /// True when the last colour that was written is not dark. @return true when the last
  /// colour that was written is not dark
  bool is_on() const {
    return shown_ != kDark;
  }
  /// The result of the last hw call of this part: 0 or a negative Link code. @return 0,
  /// or a negative Link code
  int32_t status() const {
    return last_;
  }
  /// The data pin, for the tests and for the wiring table. @return the data pin
  std::uint32_t pin() const {
    return pin_;
  }

 private:
  /// The colour of the safe level. @return soft white, or dark
  constexpr Colour safe_colour() const {
    return safe_on_ ? kSoftWhite : kDark;
  }
  /// Sends a colour. @param colour the colour @return the code of the chip
  int32_t send(Colour colour);

  std::uint32_t pin_;          ///< The data pin.
  bool safe_on_;               ///< The first colour is the soft white.
  bool needs_link_;            ///< It goes to the safe colour after a lost link.
  std::uint32_t max_hold_ms_;  ///< The hold time, 0 for no limit.
  std::uint32_t writes_ = 0;   ///< Writes of the application.
  /// The library made it safe, and the application has not written since.
  bool stopped_ = false;
  Colour shown_{};    ///< The last colour written.
  int32_t last_ = 0;  ///< The last hw result.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RGB_LED_HPP_
