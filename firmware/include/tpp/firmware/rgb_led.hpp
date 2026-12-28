// rgb_led.hpp: the addressable RGB LED (WS2812 type) that many ESP32-S3 boards have in place of a plain LED, on one data pin. It has the calls of Led, so the
// application code does not change: set(bool) and is_on(). On is a soft white, off is dark; show(Colour) shows any other colour. It talks to the chip only through tpp_hw_rgb_write (tpp/hw.h).
#ifndef TPP_FIRMWARE_RGB_LED_HPP_
#define TPP_FIRMWARE_RGB_LED_HPP_

#include <cstdint>

#include "tpp/firmware/colour.hpp"
#include "tpp/firmware/parts.hpp"

namespace tpp::fw {

/// An RGB LED on one data pin. A level on the pin cannot switch it off: it shows its last colour until another is sent, over a restart of the chip too. So the
/// runner calls make_safe() in Boot, before a restart and after a lost link: it sends the safe colour (dark, unless wire.safe is the on level of the wire).
class RgbLed final : public Part {
 public:
  /// The level of each colour channel for "on": a soft white, because full brightness is unpleasant.
  static constexpr std::uint8_t kOnLevel = 16;
  /// The colour of "on".
  static constexpr Colour kSoftWhite{kOnLevel, kOnLevel, kOnLevel};
  /// A part on the data pin of wire; wire.safe says whether the first colour is on (the on level) or dark (the other).
  constexpr explicit RgbLed(const Wire& wire)
      : pin_(wire.pin), safe_on_(wire.safe == (wire.active == Active::High ? 1 : 0)), needs_link_(wire.needs_link) {}
  /// Writes the safe colour; 0 or a negative Link code. A part that fails is faulty and the device goes on.
  int32_t start() override;
  /// Sends the safe colour; 0 or a negative Link code.
  int32_t make_safe() override { return set(safe_on_); }
  /// True when it needs the link and does not show the safe colour.
  bool away_from_safe() const override { return needs_link_ && shown_ != (safe_on_ ? kSoftWhite : kDark); }
  /// What its line of the wiring says.
  bool needs_link() const override { return needs_link_; }
  /// Shows the soft white (true) or dark (false); 0 or the code of the hw. A refusal shows in status() and leaves the state as it was.
  int32_t set(bool on) { return show(on ? kSoftWhite : kDark); }
  /// Shows a colour; 0 or the code of the hw. A refusal shows in status() and leaves the state as it was. It returns when the LED has the colour: on the ESP32-S3
  /// about 0.33 ms (24 bits of 1.2 us, then the 300 us that latch them), CALCULATED from hw/esp-idf/rgb.c, not measured on a board; 40 calls a second then keep the
  /// runner's task for 13 ms of each second (1.3 %). A transfer that hangs is given up after 50 ms.
  int32_t show(Colour colour);
  /// The last colour that was written.
  Colour colour() const { return shown_; }
  /// True when the last colour that was written is not dark.
  bool is_on() const { return shown_ != kDark; }
  /// The result of the last hw call of this part: 0 or a negative Link code.
  int32_t status() const { return last_; }
  /// The data pin, for the tests and for the wiring table.
  std::uint32_t pin() const { return pin_; }

 private:
  std::uint32_t pin_;   ///< The data pin.
  bool safe_on_;        ///< The first colour is the soft white.
  bool needs_link_;     ///< It goes to the safe colour after a lost link.
  Colour shown_{};      ///< The last colour written.
  int32_t last_ = 0;    ///< The last hw result.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RGB_LED_HPP_
