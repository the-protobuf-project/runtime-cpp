// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/tests/pin_desk_test.cpp pin_desk_test.cpp: the pins of the pin
 * commands: the four rules, setup, write with and without a hold, read, watch, and going
 * back to the safe level. @ingroup fw_pins */
#include "gtest/gtest.h"
#include "tpp/firmware/pins/pin_desk.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::PinDesk;
using tpp::fw::PinRules;
using tpp::fw::PinVerdict;
namespace code = tpp::fw::code;
namespace sim = tpp::fw::sim;

namespace {
/// Pins 0 to 39; the board needs 19.
constexpr tpp::fw::BoardPins kBoard{.exist = (std::uint64_t{1} << 40) - 1,
                                    .refused = std::uint64_t{1} << 19};
/// Pin 2 has a part.
constexpr tpp::fw::Wire kWires[] = {
    {"led", 2, tpp::fw::Role::Output, tpp::fw::Active::High, 0, false}};
/// A desk on a new chip with the rules above.
PinDesk Desk(bool open = true) {
  sim::reset();
  PinDesk d;
  d.set_rules(PinRules(kBoard, kWires, open));
  return d;
}
/// Keeps the last post of a watch.
struct Posted {
  int count = 0;            ///< Posts.
  std::uint32_t what = 0;   ///< The last what.
  std::uint32_t value = 0;  ///< The last value.
  /// The post function.
  static std::int32_t Post(void* ctx, std::uint32_t what, std::uint32_t value) {
    auto* p = static_cast<Posted*>(ctx);
    *p = Posted{p->count + 1, what, value};
    return 0;
  }
};

TEST(PinRules, SayWhyAPinIsRefused) {
  const PinRules open(kBoard, kWires, true);
  EXPECT_EQ(open.check(4), PinVerdict::Allowed);
  EXPECT_EQ(open.check(2), PinVerdict::Wired);
  EXPECT_EQ(open.check(19), PinVerdict::Board);
  for (const std::int32_t pin : {-1, 40, 63, 64, INT32_MAX, INT32_MIN}) {
    EXPECT_EQ(open.check(pin), PinVerdict::NoSuchPin) << pin;
  }
  EXPECT_EQ(PinRules(kBoard, kWires, false).check(4), PinVerdict::Closed);
  EXPECT_EQ(PinRules().check(4), PinVerdict::NoSuchPin);
}

TEST(PinDesk, ARefusedPinIsNeverTouched) {
  PinDesk d = Desk();
  std::int32_t level = 0;
  for (const std::int32_t pin : {2, 19}) {
    EXPECT_EQ(d.setup(pin, TPP_HW_PIN_OUTPUT, 0).code, code::kPermissionDenied);
    EXPECT_EQ(d.write(pin, 1, PinDesk::kUntilNextWrite, 0).code, code::kPermissionDenied);
    EXPECT_EQ(d.read(pin, level).code, code::kPermissionDenied);
    EXPECT_EQ(d.watch(pin, true, 0, &Posted::Post, nullptr).code,
              code::kPermissionDenied);
  }
  EXPECT_EQ(d.setup(64, TPP_HW_PIN_OUTPUT, 0).code, code::kOutOfRange);
  EXPECT_EQ(sim::action_count(), 0u);
  EXPECT_EQ(sim::refusals(), 0u);
  EXPECT_EQ(Desk(false).setup(4, TPP_HW_PIN_INPUT, 0).code, code::kPermissionDenied);
}

TEST(PinDesk, AnOutputHoldsAndGoesBackToItsSafeLevel) {
  PinDesk d = Desk();
  EXPECT_EQ(d.write(4, 1, PinDesk::kUntilNextWrite, 0).code,
            code::kFailedPrecondition);  // not set up
  ASSERT_TRUE(d.setup(4, TPP_HW_PIN_OUTPUT, 1).ok());
  EXPECT_EQ(sim::level(4), 1);  // the safe level, from the first moment
  EXPECT_EQ(sim::action_count(), 1u);
  EXPECT_FALSE(d.away_from_safe());
  ASSERT_TRUE(d.write(4, 0, 250, 1000).ok());
  EXPECT_TRUE(d.away_from_safe());
  EXPECT_EQ(d.next(), 1250u);
  EXPECT_EQ(d.expire(1249), 0u);
  EXPECT_EQ(sim::level(4), 0);
  EXPECT_EQ(d.expire(1250), 1u);
  EXPECT_EQ(sim::level(4), 1);
  EXPECT_EQ(d.next(), UINT64_MAX);
  ASSERT_TRUE(d.write(4, 0, PinDesk::kUntilNextWrite, 2000).ok());
  EXPECT_EQ(d.next(), UINT64_MAX);
  d.make_safe();
  EXPECT_EQ(sim::level(4), 1);
  EXPECT_FALSE(d.away_from_safe());
}

TEST(PinDesk, AWatchReportsEachChangeUntilItIsStoppedOrThePinIsSetUpAgain) {
  PinDesk d = Desk();
  Posted posted;
  ASSERT_TRUE(d.setup(5, TPP_HW_PIN_INPUT_PULL_UP, 0).ok());
  std::int32_t level = 0;
  ASSERT_TRUE(d.read(5, level).ok());
  EXPECT_EQ(level, 1);
  ASSERT_TRUE(d.watch(5, true, 0x100, &Posted::Post, &posted).ok());
  EXPECT_TRUE(d.watched(5));
  sim::set_input(5, 0);
  EXPECT_EQ(posted.count, 1);
  EXPECT_EQ(posted.what, 0x105u);
  EXPECT_EQ(posted.value, 0u);
  ASSERT_TRUE(d.watch(5, false, 0, nullptr, nullptr).ok());
  sim::set_input(5, 1);
  EXPECT_EQ(posted.count, 1);
  ASSERT_TRUE(d.watch(5, true, 0, &Posted::Post, &posted).ok());
  ASSERT_TRUE(d.setup(5, TPP_HW_PIN_OUTPUT, 0).ok());
  EXPECT_FALSE(d.watched(5));
  EXPECT_FALSE(sim::watching(5));
  EXPECT_EQ(d.watch(5, true, 0, &Posted::Post, &posted).code,
            code::kFailedPrecondition);  // an output
  ASSERT_TRUE(d.setup(5, TPP_HW_PIN_INPUT, 0).ok());
  EXPECT_EQ(d.write(5, 1, 0, 0).code, code::kFailedPrecondition);  // an input
}

TEST(PinDesk, HasRoomForAFixedNumberOfPins) {
  sim::reset();
  PinDesk d;
  d.set_rules(PinRules({.exist = ~std::uint64_t{0}}, {}, true));
  for (std::int32_t pin = 0; pin < static_cast<std::int32_t>(PinDesk::kMaxPins); ++pin) {
    ASSERT_TRUE(d.setup(pin, TPP_HW_PIN_INPUT, 0).ok());
  }
  EXPECT_EQ(d.setup(50, TPP_HW_PIN_INPUT, 0).code, code::kResourceExhausted);
  EXPECT_TRUE(d.setup(3, TPP_HW_PIN_OUTPUT, 0).ok());  // one that has a place already
  EXPECT_EQ(d.setup(4, TPP_HW_PIN_OUTPUT_OPEN_DRAIN, 0).code,
            code::kUnimplemented);                     // the simulated chip has none
  EXPECT_TRUE(d.setup(50, TPP_HW_PIN_INPUT, 0).ok());  // and its place is free again
}

}  // namespace
