// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/colour_wheel_test.cpp colour_wheel_test.cpp: FromHsv over
 * the whole circle: the six corners, smooth ways between them, the same strength
 * everywhere, white, the lowest levels, and numbers out of range. @ingroup fw_parts */
#include <algorithm>
#include <cstdlib>

#include "gtest/gtest.h"
#include "tpp/firmware.hpp"

using tpp::fw::Colour;
using tpp::fw::FromHsv;
using tpp::fw::kDark;

namespace {
/// The strongest channel.
int Most(Colour c) {
  return std::max({c.red, c.green, c.blue});
}
/// The weakest channel.
int Least(Colour c) {
  return std::min({c.red, c.green, c.blue});
}

TEST(ColourWheel, TheSixCornersArePure) {
  static_assert(FromHsv(0, 100, 100) == Colour{255, 0, 0});
  EXPECT_TRUE(FromHsv(60, 100, 100) == (Colour{255, 255, 0}));
  EXPECT_TRUE(FromHsv(120, 100, 100) == (Colour{0, 255, 0}));
  EXPECT_TRUE(FromHsv(180, 100, 100) == (Colour{0, 255, 255}));
  EXPECT_TRUE(FromHsv(240, 100, 100) == (Colour{0, 0, 255}));
  EXPECT_TRUE(FromHsv(300, 100, 100) == (Colour{255, 0, 255}));
  EXPECT_TRUE(
      FromHsv(30, 100, 100) ==
      (Colour{255, 64, 0}));  // half as strong to the eye is a quarter of the light
}

TEST(ColourWheel, TheWholeCircleHasOneStrengthAndNoJump) {
  for (const int full : {255, 60}) {
    Colour last = FromHsv(359, 100, 100, static_cast<std::uint8_t>(full));
    for (std::uint32_t hue = 0; hue <= 720; ++hue) {
      const Colour now = FromHsv(hue, 100, 100, static_cast<std::uint8_t>(full));
      EXPECT_EQ(Most(now), full) << hue;
      EXPECT_EQ(Least(now), 0) << hue;
      const int step =
          std::max({std::abs(now.red - last.red), std::abs(now.green - last.green),
                    std::abs(now.blue - last.blue)});
      EXPECT_LE(step * 28, full) << hue;  // no step over a 28th of the whole: 1/60 of the
                                          // way, squared, is at most 2/60 of the light
      last = now;
    }
  }
}

TEST(ColourWheel, SaturationGoesFromWhiteToThePureColour) {
  for (std::uint32_t hue = 0; hue < 360; ++hue) {
    EXPECT_TRUE(FromHsv(hue, 0, 100, 60) == (Colour{60, 60, 60}));
    int last = 255;
    for (std::uint32_t saturation = 0; saturation <= 100; ++saturation) {
      const Colour c = FromHsv(hue, saturation, 100);
      EXPECT_EQ(Most(c), 255);
      EXPECT_LE(Least(c), last);
      last = Least(c);
    }
    EXPECT_EQ(last, 0);
  }
}

TEST(ColourWheel, BrightnessNeverFallsAndOnlyZeroIsDark) {
  for (std::uint32_t hue = 0; hue < 360; hue += 7) {
    for (const int full : {1, 60, 255}) {
      int last = 0;
      EXPECT_TRUE(FromHsv(hue, 100, 0, static_cast<std::uint8_t>(full)) == kDark);
      for (std::uint32_t brightness = 1; brightness <= 100; ++brightness) {
        const int now =
            Most(FromHsv(hue, 100, brightness, static_cast<std::uint8_t>(full)));
        EXPECT_GE(now, std::max(last, 1));
        last = now;
      }
      EXPECT_EQ(last, full);
    }
  }
  EXPECT_EQ(FromHsv(0, 100, 50, 60).red, 15);  // half as bright to the eye
}

TEST(ColourWheel, NumbersOutOfRangeAreHarmless) {
  EXPECT_TRUE(FromHsv(360, 100, 100) == FromHsv(0, 100, 100));
  EXPECT_TRUE(FromHsv(10, 101, UINT32_MAX) == FromHsv(10, 100, 100));
  EXPECT_LE(Most(FromHsv(UINT32_MAX, UINT32_MAX, UINT32_MAX, 60)), 60);
  EXPECT_TRUE(FromHsv(10, 100, 100, 0) == kDark);
}

}  // namespace
