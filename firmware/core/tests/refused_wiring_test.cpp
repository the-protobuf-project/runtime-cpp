// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/refused_wiring_test.cpp refused_wiring_test.cpp: a wiring or
 * a part that the runner refuses still leaves every output it can at its safe level when
 * boot() is called. @ingroup fw_core */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Active;
using tpp::fw::Led;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
using tpp::link::Status;
namespace sim = tpp::fw::sim;

namespace {

TEST(RefusedWiring, OneBadOutputDoesNotStopTheOthersFromBeingSafe) {
  sim::reset();
  constexpr Wire table[] = {
      {"pump", 2, Role::Output, Active::Low, 1, true},
      {"bad", 3, Role::Output, Active::High, 2, false},     // no such level
      {"ghost", 99, Role::Output, Active::High, 0, false},  // no such pin
      {"heater", 4, Role::Output, Active::Low, 1, true}};
  Runner runner;
  EXPECT_EQ(runner.wire(table), Status::InvalidArgument);
  EXPECT_FALSE(runner.boot(10).ok());
  for (const std::uint32_t pin : {2u, 4u}) {
    EXPECT_TRUE(sim::is_output(pin)) << pin;
    EXPECT_EQ(sim::level(pin), 1) << pin;
  }
  EXPECT_FALSE(sim::is_output(3));
}

TEST(RefusedWiring, APinThatIsWiredTwiceIsSafeToo) {
  sim::reset();
  constexpr Wire table[] = {{"one", 2, Role::Output, Active::Low, 1, false},
                            {"two", 2, Role::Output, Active::Low, 1, false},
                            {"three", 5, Role::Output, Active::Low, 1, false}};
  Runner runner;
  EXPECT_FALSE(runner.wire(table).ok());
  EXPECT_TRUE(runner.boot(10).ok());
  EXPECT_EQ(sim::level(2), 1);
  EXPECT_EQ(sim::level(5), 1);
}

TEST(RefusedWiring, APartTooManyLeavesEveryOutputSafe) {
  sim::reset();
  constexpr Wire table[] = {{"a", 2, Role::Output, Active::Low, 1, false},
                            {"b", 3, Role::Output, Active::Low, 1, false},
                            {"c", 4, Role::Output, Active::Low, 1, false},
                            {"d", 5, Role::Output, Active::Low, 1, false},
                            {"e", 6, Role::Output, Active::Low, 1, false},
                            {"f", 7, Role::Output, Active::Low, 1, false},
                            {"g", 8, Role::Output, Active::Low, 1, false},
                            {"h", 9, Role::Output, Active::Low, 1, false},
                            {"i", 10, Role::Output, Active::Low, 1, false}};
  Led leds[] = {Led(table[0]), Led(table[1]), Led(table[2]), Led(table[3]), Led(table[4]),
                Led(table[5]), Led(table[6]), Led(table[7]), Led(table[8])};
  Runner runner;
  Status st = runner.wire(table);
  for (Led& led : leds) {
    st = st.ok() ? runner.add(led) : st;
  }
  EXPECT_EQ(st, Status::WouldBlock);
  EXPECT_TRUE(runner.boot(10).ok());  // what an entry does when wiring failed
  for (const Wire& w : table) {
    EXPECT_EQ(sim::level(w.pin), 1) << w.part;
  }
}

}  // namespace
