// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/pins_test.cpp tpp_hw_pin_* of hw/arduino over the fake
 * core: the first level of an output, every refusal, and the watch. @ingroup fw_hw */
#include <cstdint>
#include <vector>

#include "fake.hpp"
#include "gtest/gtest.h"
#include "tpp/hw.h"
#include "tpp/hw_analog.h"

namespace {

using fake::chip;
using Levels = std::vector<int>;

/// What the post of a watched pin got: how often, the last record and whether it came in
/// a critical section.
struct Post {
  int calls = 0;
  std::uint32_t what = 0, value = 9;
  bool in_section = false;
};

/// The post hook of the pins: keeps the last post, and whether it came inside the
/// critical section.
std::int32_t post(void* ctx, std::uint32_t what, std::uint32_t value) {
  Post& p = *static_cast<Post*>(ctx);
  ++p.calls;
  p.what = what;
  p.value = value;
  p.in_section = chip.in_section != 0;
  return TPP_LINK_OK;
}

TEST(ArduinoPins, AnOutputShowsNoOtherLevelThanItsFirst) {
  fake::reset();
  ASSERT_EQ(tpp_hw_pin_setup(2, TPP_HW_PIN_OUTPUT, 1), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pin_setup(3, TPP_HW_PIN_OUTPUT_OPEN_DRAIN, 1), TPP_LINK_OK);
  EXPECT_TRUE(chip.pads[2].shown == Levels({1}) ||
              chip.pads[2].shown == Levels({fake::kFloating, 1}));
  EXPECT_TRUE(chip.pads[3].shown == Levels({fake::kFloating, 1}));
  EXPECT_EQ(chip.pads[3].mode, 0x13);
  ASSERT_EQ(tpp_hw_pin_setup(2, TPP_HW_PIN_OUTPUT, 0),
            TPP_LINK_OK);  // again, with the other level
  EXPECT_EQ(fake::shows(2), 0);
  std::int32_t level = 9;
  EXPECT_EQ(tpp_hw_pin_write(2, 1), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_pin_read(2, &level), TPP_LINK_OK);
  EXPECT_EQ(level, 1);
}

TEST(ArduinoPins, RefusesWhatTheHeaderSays) {
  fake::reset();
  std::int32_t level = 0;
  for (const std::uint32_t pin :
       {22u, 25u, 49u, 97u, 256u + 2u,
        0xFFFFFFFFu}) {  // 97 is the LED of the core, 258 is pin 2 in eight bits
    EXPECT_EQ(tpp_hw_pin_setup(pin, TPP_HW_PIN_OUTPUT, 0), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_hw_pin_write(pin, 0), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_hw_pin_read(pin, &level), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_hw_pin_watch(pin, TPP_HW_EDGE_BOTH, 0, &post, nullptr),
              TPP_LINK_E_INVALID_ARGUMENT);
  }
  EXPECT_EQ(tpp_hw_pin_setup(4, TPP_HW_PIN_OUTPUT, 2), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_setup(4, static_cast<tpp_hw_pin_mode>(7), 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_pin_write(4, 1), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_hw_pin_read(4, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  ASSERT_EQ(tpp_hw_pin_setup(4, TPP_HW_PIN_INPUT_PULL_UP, 77),
            TPP_LINK_OK);  // an input ignores the level
  EXPECT_EQ(chip.pads[4].mode, 0x05);
  EXPECT_EQ(tpp_hw_pin_write(4, 1), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_hw_pin_write(4, 2), TPP_LINK_E_INVALID_ARGUMENT);
  chip.pin_fails = true;
  EXPECT_EQ(tpp_hw_pin_setup(5, TPP_HW_PIN_OUTPUT, 0),
            TPP_LINK_E_IO);  // the core says nothing, we do
  EXPECT_EQ(tpp_hw_pin_write(5, 1), TPP_LINK_E_BAD_STATE);
}

TEST(ArduinoPins, AWatchPostsTheLevelOfEachEdge) {
  fake::reset();
  Post seen;
  ASSERT_EQ(tpp_hw_pin_setup(0, TPP_HW_PIN_INPUT_PULL_DOWN, 0),
            TPP_LINK_OK);  // pin 0: its number would be a NULL argument
  ASSERT_EQ(tpp_hw_pin_watch(0, TPP_HW_EDGE_BOTH, 41, &post, &seen), TPP_LINK_OK);
  fake::drive(0, 1);
  EXPECT_EQ(seen.calls, 1);
  EXPECT_EQ(seen.what, 41u);
  EXPECT_EQ(seen.value, 1u);
  EXPECT_FALSE(seen.in_section);  // post wakes a task: never inside the critical section
  fake::drive(0, 0);
  EXPECT_EQ(seen.calls, 2);
  EXPECT_EQ(seen.value, 0u);
  ASSERT_EQ(tpp_hw_pin_watch(0, TPP_HW_EDGE_FALLING, 42, &post, &seen),
            TPP_LINK_OK);  // replaces the first
  fake::drive(0, 1);
  EXPECT_EQ(seen.calls, 2);
  fake::drive(0, 0);
  EXPECT_EQ(seen.calls, 3);
  EXPECT_EQ(seen.what, 42u);
  ASSERT_EQ(tpp_hw_pin_watch(0, TPP_HW_EDGE_NONE, 0, nullptr, nullptr), TPP_LINK_OK);
  fake::drive(0, 1);
  fake::drive(0, 0);
  EXPECT_EQ(seen.calls, 3);
  EXPECT_EQ(chip.bad_calls, 0);
  EXPECT_EQ(chip.in_section, 0);
}

TEST(ArduinoPins, AnInterruptWithoutItsArgumentPostsNothing) {
  fake::reset();
  Post seen;
  ASSERT_EQ(tpp_hw_pin_setup(8, TPP_HW_PIN_INPUT, 0), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pin_watch(8, TPP_HW_EDGE_BOTH, 1, &post, &seen), TPP_LINK_OK);
  // The core clears its handler and then the argument, with no lock: an interrupt on the
  // other core can fall in between, and then passes no argument at all.
  auto* const arg = static_cast<char*>(chip.pads[8].arg);
  for (void* bad : {static_cast<void*>(nullptr), static_cast<void*>(&seen),
                    static_cast<void*>(arg + 1), static_cast<void*>(arg + 0x10000)}) {
    chip.pads[8].isr(bad);
  }
  EXPECT_EQ(seen.calls, 0);
  EXPECT_EQ(chip.in_section, 0);
  chip.pads[8].isr(arg);
  EXPECT_EQ(seen.calls, 1);
}

TEST(ArduinoPins, ASetupEndsTheWatchAndAWatchNeedsAnInput) {
  fake::reset();
  Post seen;
  EXPECT_EQ(tpp_hw_pin_watch(6, TPP_HW_EDGE_BOTH, 0, &post, &seen), TPP_LINK_E_BAD_STATE);
  ASSERT_EQ(tpp_hw_pin_setup(6, TPP_HW_PIN_INPUT, 0), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_pin_watch(6, TPP_HW_EDGE_NONE, 0, nullptr, nullptr),
            TPP_LINK_OK);  // no watch yet, and no interrupt service
  EXPECT_EQ(tpp_hw_pin_watch(6, TPP_HW_EDGE_BOTH, 0, nullptr, &seen),
            TPP_LINK_E_INVALID_ARGUMENT);
  volatile int no_edge = 9;  // read at run time: GCC refuses a constant outside the
                             // enumeration, and a C caller can still pass one
  EXPECT_EQ(tpp_hw_pin_watch(6, static_cast<tpp_hw_edge>(no_edge), 0, &post, &seen),
            TPP_LINK_E_INVALID_ARGUMENT);
  chip.service_fails = true;
  EXPECT_EQ(tpp_hw_pin_watch(6, TPP_HW_EDGE_BOTH, 0, &post, &seen), TPP_LINK_E_IO);
  chip.service_fails = false;
  ASSERT_EQ(tpp_hw_pin_watch(6, TPP_HW_EDGE_BOTH, 0, &post, &seen), TPP_LINK_OK);
  ASSERT_EQ(tpp_hw_pin_setup(6, TPP_HW_PIN_INPUT_PULL_UP, 0), TPP_LINK_OK);
  fake::drive(6, 1);
  EXPECT_EQ(seen.calls, 0);
  EXPECT_EQ(chip.bad_calls, 0);
}

TEST(ArduinoPins, ASetupLetsAFrozenPadGoAtTheNewLevel) {
  fake::reset();
  chip.pads[7].held = true;  // a restart in the middle of tpp_hw_pwm_setup
  ASSERT_EQ(tpp_hw_pin_setup(7, TPP_HW_PIN_OUTPUT, 1), TPP_LINK_OK);
  EXPECT_TRUE(chip.pads[7].shown == Levels({1}));
}

}  // namespace
