// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/effects/tests/fade_test.cpp fade_test.cpp: the colours of a Fade at
 * every millisecond: exact ends, no jump, a breath with no step that shows, and odd
 * times. @ingroup fw_effects */
#include <algorithm>
#include <cstdlib>

#include "gtest/gtest.h"
#include "tpp/firmware.hpp"

using tpp::fw::Colour;
using tpp::fw::Fade;
using tpp::fw::kDark;
using tpp::fw::Mix;

namespace {
/// The largest change of a channel between two colours.
int Jump(Colour a, Colour b) {
  return std::max(
      {std::abs(a.red - b.red), std::abs(a.green - b.green), std::abs(a.blue - b.blue)});
}

TEST(Fade, MixKeepsBothEndsExactForEveryLevelAndNeverTurnsBack) {
  for (int v = 0; v < 256; ++v) {
    const Colour c{static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(255 - v), 7};
    EXPECT_TRUE(Mix(c, kDark, 0) == c);
    EXPECT_TRUE(Mix(kDark, c, 65536) == c);
    EXPECT_TRUE(Mix(kDark, c, UINT32_MAX) == c);
    EXPECT_TRUE(Mix(c, c, 30000) == c);
  }
  int last = 0;
  for (std::uint32_t way = 0; way <= 65536; way += 64) {
    const int now = Mix(kDark, {255, 0, 0}, way).red;
    EXPECT_GE(now, last);
    EXPECT_LE(now - last, 1);
    last = now;
  }
  EXPECT_EQ(last, 255);
  EXPECT_EQ(Mix(kDark, {200, 0, 0}, 32768).red,
            50);  // half way for the eye is a quarter of the light
}

TEST(Fade, GoesToAColourAndStays) {
  Fade f;
  EXPECT_TRUE(f.at(0) == kDark);
  EXPECT_FALSE(f.moving(0));
  f.to({0, 40, 0}, 600, 1000);
  EXPECT_TRUE(f.at(1000) == kDark);
  EXPECT_TRUE(f.at(0) == kDark);  // before the start
  EXPECT_TRUE(f.moving(1599));
  EXPECT_FALSE(f.moving(1600));
  EXPECT_TRUE(f.at(1600) == (Colour{0, 40, 0}));
  EXPECT_TRUE(f.at(UINT64_MAX) == (Colour{0, 40, 0}));
  f.to({9, 9, 9}, 0, 2000);  // at once
  EXPECT_TRUE(f.at(2000) == (Colour{9, 9, 9}));
}

TEST(Fade, ANewChangeInTheMiddleOfAnotherMakesNoJump) {
  Fade f;
  f.breathe({0, 4, 12}, {0, 12, 48}, 4000, 800, 0);
  for (std::uint64_t cut :
       {1ull, 399ull, 800ull, 1700ull, 2799ull, 2800ull, 4801ull, 100000ull}) {
    Fade g = f;
    const Colour before = g.at(cut);
    g.to({48, 0, 0}, 600, cut);
    EXPECT_TRUE(g.at(cut) == before);
    EXPECT_LE(Jump(g.at(cut + 25), before), 2);
  }
}

TEST(Fade, ABreathFrom20At40FramesASecondHasNoStepOverFivePercent) {
  Fade f;
  const Colour low{0, 0, 20};
  const Colour high{0, 0, 90};
  f.breathe(low, high, 4000, 800, 0);
  int least = 255;
  int most = 0;
  for (std::uint64_t t = 800; t < 20800; t += 25) {
    const Colour a = f.at(t);
    const Colour b = f.at(t + 25);
    EXPECT_LE(Jump(a, b) * 20, std::min(a.blue, b.blue));
    least = std::min<int>(least, a.blue);
    most = std::max<int>(most, a.blue);
  }
  EXPECT_EQ(least, 20);
  EXPECT_EQ(most, 90);
  EXPECT_TRUE(f.at(800) == low);
  EXPECT_TRUE(f.at(2800) == high);
  EXPECT_TRUE(f.at(4800) == low);
  EXPECT_TRUE(f.moving(UINT64_MAX));
}

TEST(Fade, AVeryLongUptimeAndVeryShortPeriodsAreFine) {
  Fade f;
  const std::uint64_t late = 1ull << 60;
  f.breathe({10, 10, 10}, {40, 40, 40}, UINT32_MAX, UINT32_MAX, late);
  EXPECT_TRUE(f.at(late + UINT32_MAX) == (Colour{10, 10, 10}));
  EXPECT_TRUE(f.at(late + UINT32_MAX + UINT32_MAX / 2) == (Colour{40, 40, 40}));
  for (std::uint32_t period : {0u, 1u}) {
    f.breathe({10, 10, 10}, {40, 40, 40}, period, 0, late);
    EXPECT_FALSE(f.moving(late));
    EXPECT_TRUE(f.at(late + 77) == (Colour{10, 10, 10}));
  }
}

}  // namespace
