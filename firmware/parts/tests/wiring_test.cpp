// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/wiring_test.cpp wiring_test.cpp: the wiring table: lookup
 * by name and the check of a table. @ingroup fw_parts */
#include "gtest/gtest.h"
#include "tpp/firmware/parts/wiring.hpp"

using tpp::fw::Role;
using tpp::fw::Wire;

namespace {

TEST(Wiring, FindsAPartByNameAndNullOtherwise) {
  const Wire table[] = {{"led", 2, Role::Output, tpp::fw::Active::High, 0, false},
                        {"button", 4, Role::Input, tpp::fw::Active::High, 0, false}};
  const Wire* led = tpp::fw::FindWire(table, "led");
  ASSERT_TRUE(led != nullptr);
  EXPECT_EQ(led->pin, 2u);
  EXPECT_EQ(tpp::fw::FindWire(table, "button")->pin, 4u);
  EXPECT_TRUE(tpp::fw::FindWire(table, "lamp") == nullptr);
  EXPECT_TRUE(tpp::fw::FindWire(table, "") == nullptr);
  EXPECT_TRUE(tpp::fw::FindWire(table, nullptr) == nullptr);
  EXPECT_TRUE(tpp::fw::FindWire({}, "led") == nullptr);
}

TEST(Wiring, ATableIsValidWhenSafeLevelsAndPinsAreRight) {
  const Wire good[] = {{"led", 2, Role::Output, tpp::fw::Active::High, 1, false},
                       {"relay", 3, Role::Output, tpp::fw::Active::High, 0, true},
                       {"button", 4, Role::Input, tpp::fw::Active::High, 0, false}};
  EXPECT_TRUE(tpp::fw::WiringValid(good));
  EXPECT_TRUE(tpp::fw::WiringValid({}));
  const Wire twice[] = {{"a", 2, Role::Output, tpp::fw::Active::High, 0, false},
                        {"b", 2, Role::Input, tpp::fw::Active::High, 0, false}};
  EXPECT_FALSE(tpp::fw::WiringValid(twice));
  const Wire level[] = {{"a", 2, Role::Output, tpp::fw::Active::High, 2, false}};
  EXPECT_FALSE(tpp::fw::WiringValid(level));
  const Wire noname[] = {{nullptr, 2, Role::Output, tpp::fw::Active::High, 0, false}};
  EXPECT_FALSE(tpp::fw::WiringValid(noname));
  const Wire empty[] = {{"", 2, Role::Output, tpp::fw::Active::High, 0, false}};
  EXPECT_FALSE(tpp::fw::WiringValid(empty));
}

}  // namespace
