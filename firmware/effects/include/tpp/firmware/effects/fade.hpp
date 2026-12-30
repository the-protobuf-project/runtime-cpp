// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/effects/include/tpp/firmware/effects/fade.hpp fade.hpp: colours that
 * change smoothly: a Fade says which colour to show at a time (no part, no clock, no
 * heap), and a Glow shows it on an RgbLed from the runner's alarms. @ingroup fw_effects
 */
#ifndef TPP_FIRMWARE_FADE_HPP_
#define TPP_FIRMWARE_FADE_HPP_

#include <cstdint>

#include "tpp/firmware/parts/colour.hpp"
#include "tpp/firmware/parts/rgb_led.hpp"
#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

/// The colour that lies part of the way from one to another, as the eye sees it (gamma
/// 2): way 0 is from, 65536 is to, 32768 looks half way. More than 65536 is to.
/// @param from the colour at the start @param to the colour at the end @param way how
/// far, 0 to 65536 @return the colour part of the way
Colour Mix(Colour from, Colour to, std::uint32_t way);

/// A change of colour over time. Every change starts at the colour of that moment, so a
/// new one in the middle of another makes no jump. It starts and ends slowly.
///
/// An LED has only 256 levels, and the lowest are far apart: 2 is twice the light of 1.
/// Nothing here alternates two levels to make one between them, because at 40 frames a
/// second that flickers. So keep the low colour of a breath at 20 or more in every
/// channel that it uses: a step is then at most 5 % of the light.
class Fade {
 public:
  /// Goes to a colour in ms and stays there. 0: at once. @param colour the colour to go
  /// to @param ms the time to take, 0 for at once @param now the time now, in ms
  void to(Colour colour, std::uint32_t ms, std::uint64_t now);
  /// Goes to low in ms, and from there to high and back in every period, until the next
  /// call. A period under 2 stays at low. @param low the low colour @param high the high
  /// colour @param period the period of a breath, in ms @param ms the time to go to low
  /// @param now the time now, in ms
  void breathe(Colour low, Colour high, std::uint32_t period, std::uint32_t ms,
               std::uint64_t now);
  /// The colour at now. A now before the start of the change is its start. @param now the
  /// time now, in ms @return the colour at now
  Colour at(std::uint64_t now) const;
  /// True while the colour still changes after now. @param now the time now, in ms
  /// @return true while the colour still changes after now
  bool moving(std::uint64_t now) const {
    return half_ != 0 || now < start_ + ms_;
  }
  /// Where it goes: the colour at the end, or the high colour of a breath. @return the
  /// colour at the end, or the high colour of a breath
  Colour goal() const {
    return half_ != 0 ? high_ : low_;
  }

 private:
  Colour from_{};  ///< The colour when the change began.
  /// The colour at the end of the change, and the low one of a breath.
  Colour low_{};
  Colour high_{};            ///< The high colour of a breath.
  std::uint64_t start_ = 0;  ///< When the change began.
  std::uint32_t ms_ = 0;     ///< How long it takes.
  std::uint32_t half_ = 0;   ///< Half a period of the breath; 0: no breath.
};

/// Shows a Fade on an RgbLed: 40 frames a second while the colour changes, one alarm of
/// the runner, and no alarm when it stands still. A frame that has the colour of the one
/// before is not sent. Call it on the runner's task, after the start (in started(), a
/// handler, an alarm). For max_hold_ms the new write of the application is the call of
/// to() or breathe(), also with the same colours. The frames are none: a breath that
/// nobody asks for again ends at the safe colour. After the library made the LED safe
/// (the hold time, a lost link with needs_link) no frame is sent until the next call,
/// which starts from that colour.
class Glow {
 public:
  static constexpr std::uint32_t kFrameMs = 25;  ///< Between two frames.
  /// After a colour that the LED refused, so that it does not go on showing an old one.
  static constexpr std::uint32_t kRetryMs = 1000;

  /// Shows on led, which must outlive it. @param led the LED, which must outlive it
  constexpr explicit Glow(RgbLed& led) : led_(led) {}
  /// Goes to a colour in ms and stays there. @param runner the runner @param colour the
  /// colour to go to @param ms the time to take, 0 for at once
  void to(Runner& runner, Colour colour, std::uint32_t ms);
  /// Goes to low in ms and breathes between low and high from there. @param runner the
  /// runner @param low the low colour @param high the high colour @param period the
  /// period of a breath, in ms @param ms the time to go to low
  void breathe(Runner& runner, Colour low, Colour high, std::uint32_t period,
               std::uint32_t ms);

 private:
  /// What every new change does first: it is a new write for the hold time. @param runner
  /// the runner
  void begin(const Runner& runner);
  /// Shows the colour of now and sets the alarm for the next frame if there is one. With
  /// no alarm free it shows the goal and stands still. @param runner the runner
  void frame(Runner& runner);

  RgbLed& led_;        ///< The part.
  Fade fade_{};        ///< The colours.
  AlarmId alarm_ = 0;  ///< The next frame, or 0.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_FADE_HPP_
