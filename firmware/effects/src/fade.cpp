// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/effects/src/fade.cpp fade.cpp: smooth changes of colour in whole
 * numbers: gamma 2 (the light is the square of what the eye sees), so the way back is a
 * square root. @ingroup fw_effects */
#include "tpp/firmware/effects/fade.hpp"

#include <algorithm>

namespace tpp::fw {
namespace {

constexpr std::uint32_t kOne = 65536;  ///< The whole way.

/// What the eye sees of an amount of light: 256 times its square root, 0 to 4087.
/// @param light the amount of light @return what the eye sees
std::uint32_t Eye(std::uint8_t light) {
  const std::uint32_t x = static_cast<std::uint32_t>(light) << 16;
  std::uint32_t root = 0;
  for (std::uint32_t bit = 2048; bit != 0; bit >>= 1) {
    if ((root + bit) * (root + bit) <= x) {
      root += bit;
    }
  }
  return root;
}

/// One channel, part of the way. @param from where it starts @param to where it goes
/// @param way how far, of kOne @return the channel
std::uint8_t MixOne(std::uint8_t from, std::uint8_t to, std::uint32_t way) {
  const std::uint32_t seen =
      (Eye(from) * (kOne - way) + Eye(to) * way) / kOne;  // at most 4087 * 65536: fits
  return static_cast<std::uint8_t>((seen * seen + kOne / 2) / kOne);
}

/// The way after t of ms, slow at both ends: 3x^2 - 2x^3. @param t the time so far
/// @param ms the whole time @return the way, of kOne
std::uint32_t Smooth(std::uint64_t t, std::uint32_t ms) {
  if (t >= ms) {
    return kOne;
  }
  const std::uint64_t x = t * kOne / ms;
  return static_cast<std::uint32_t>(x * x * (3ull * kOne - 2 * x) / kOne / kOne);
}

}  // namespace

Colour Mix(Colour from, Colour to, std::uint32_t way) {
  way = std::min(way, kOne);
  return {MixOne(from.red, to.red, way), MixOne(from.green, to.green, way),
          MixOne(from.blue, to.blue, way)};
}

void Fade::to(Colour colour, std::uint32_t ms, std::uint64_t now) {
  breathe(colour, colour, 0, ms, now);
}

void Fade::breathe(Colour low, Colour high, std::uint32_t period, std::uint32_t ms,
                   std::uint64_t now) {
  from_ = at(now);
  low_ = low;
  high_ = high;
  start_ = now;
  ms_ = ms;
  half_ = period / 2;
}

Colour Fade::at(std::uint64_t now) const {
  const std::uint64_t t = now > start_ ? now - start_ : 0;
  if (t < ms_) {
    return Mix(from_, low_, Smooth(t, ms_));
  }
  if (half_ == 0) {
    return low_;
  }
  const std::uint64_t in = (t - ms_) % (2ull * half_);
  return Mix(low_, high_, Smooth(in < half_ ? in : 2ull * half_ - in, half_));
}

void Glow::begin(const Runner& runner) {
  if (led_.stopped()) {
    fade_.to(led_.colour(), 0, runner.now());  // the library made it safe in the middle
                                               // of a change: go on from what it shows
  }
  led_.renew();
}

void Glow::to(Runner& runner, Colour colour, std::uint32_t ms) {
  begin(runner);
  fade_.to(colour, ms, runner.now());
  frame(runner);
}

void Glow::breathe(Runner& runner, Colour low, Colour high, std::uint32_t period,
                   std::uint32_t ms) {
  begin(runner);
  fade_.breathe(low, high, period, ms, runner.now());
  frame(runner);
}

void Glow::frame(Runner& runner) {
  if (alarm_ != 0) {
    (void)runner.cancel(alarm_);  // the one that runs now is gone already
  }
  alarm_ = 0;
  if (led_.stopped()) {
    return;  // the library made it safe: it stays so until the application asks for a
             // colour
  }
  const std::uint64_t now = runner.now();
  const Colour colour = fade_.at(now);
  const bool shown = (colour == led_.colour() && led_.status() == TPP_LINK_OK) ||
                     led_.show_frame(colour) == TPP_LINK_OK;
  if (shown && !fade_.moving(now)) {
    return;
  }
  const auto next = runner.once(now + (shown ? kFrameMs : kRetryMs),
                                [this, &runner](std::uint64_t) { frame(runner); });
  if (next.ok()) {
    alarm_ = next.value();
  } else {
    (void)led_.show_frame(fade_.goal());
  }
}

}  // namespace tpp::fw
