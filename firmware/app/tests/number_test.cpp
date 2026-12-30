// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/number_test.cpp number_test.cpp: NumberOf: an enum field with
 * a number that the enum does not have can be looked at (the sanitizers watch).
 * @ingroup fw_app */
#include <cstring>

#include "gtest/gtest.h"
#include "tpp/firmware.hpp"

namespace {
/// An enum as nanopb writes one: no fixed type, few values.
// As nanopb writes it, with no fixed type.
// NOLINTBEGIN(performance-enum-size)
enum Phase {
  kNone = 0,
  kThree = 3
};
// NOLINTEND(performance-enum-size)

TEST(NumberOf, AnyNumberOfTheWireCanBeRead) {
  Phase phase = kThree;
  EXPECT_EQ(tpp::fw::NumberOf(phase), 3);
  const int far = 99;
  static_assert(sizeof far == sizeof phase, "nanopb writes an int into the field");
  std::memcpy(&phase, &far, sizeof phase);
  EXPECT_EQ(tpp::fw::NumberOf(phase), 99);
}

}  // namespace
