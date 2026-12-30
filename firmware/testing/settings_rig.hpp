// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/testing/settings_rig.hpp settings_rig.hpp: a small table of settings over the simulated store, with a claim, for the tests of the settings. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_SETTINGS_RIG_HPP_
#define TPP_FIRMWARE_TESTS_SETTINGS_RIG_HPP_

#include <cstring>
#include <iterator>

#include "gtest/gtest.h"
#include "tpp/firmware/settings/settings.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_store.hpp"

namespace settings_test {

using tpp::fw::Ending;             ///< Short for the tests.
using tpp::fw::kSettingClaimHold;  ///< Short for the tests.
using tpp::fw::SettingKind;        ///< Short for the tests.
using tpp::fw::SettingRow;         ///< Short for the tests.
using tpp::fw::Settings;           ///< Short for the tests.
using tpp::fw::SettingValue;       ///< Short for the tests.
namespace code = tpp::fw::code;    ///< Short for the tests.
namespace sim = tpp::fw::sim;      ///< Short for the tests.

inline constexpr std::int32_t kLevel = 1;   ///< A signed number, -100 to 100, default -5.
inline constexpr std::int32_t kOn = 3;      ///< A flag, default yes.
inline constexpr std::int32_t kLimit = 40;  ///< An unsigned number, default 10.
inline constexpr std::int32_t kName = 41;   ///< Up to 8 bytes.
inline constexpr std::int32_t kKey = 500;   ///< Secret bytes, 4 to 16.

/// The table, as a generator would write it.
inline constexpr SettingRow kRows[] = {{kLevel, SettingKind::Signed, false, -100, 100, -5},
                                       {kOn, SettingKind::Flag, false, 0, 1, 1},
                                       {kLimit, SettingKind::Unsigned, false, 0, 4294967295, 10},
                                       {kName, SettingKind::Bytes, false, 0, 8, 0},
                                       {kKey, SettingKind::Bytes, true, 4, 16, 0}};

/// A number of 32 bits.
inline SettingValue Signed(std::int64_t n) {
  return {SettingKind::Signed, n, 0, {}};
}
/// A number from 0.
inline SettingValue Unsigned(std::int64_t n) {
  return {SettingKind::Unsigned, n, 0, {}};
}
/// Yes or no.
inline SettingValue Flag(bool on) {
  return {SettingKind::Flag, on ? 1 : 0, 0, {}};
}
/// The characters of text.
inline SettingValue Bytes(const char* text) {
  SettingValue v;
  v.kind = SettingKind::Bytes;
  v.size = static_cast<std::uint8_t>(std::strlen(text));
  std::memcpy(v.bytes, text, v.size);
  return v;
}

/// The settings of a device that has an owner, on a new chip.
struct Rig {
  /// Resets the chip before the store is used, and claims the device.
  Rig() {
    sim::reset();
    settings.claim_by(claim);
    EXPECT_EQ(claim.claim(), tpp::fw::ClaimResult::Claimed);
    settings.on_change(tpp::fw::Hook<std::int32_t>([this](std::int32_t number) { ++changes, last = number; }));
  }
  tpp::fw::Store store;                                                                                   ///< The store.
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};  ///< The button of the claim.
  tpp::fw::Claim claim{store, button};                                                                    ///< The claim.
  Settings settings{store, kRows};                                                                        ///< The settings.
  int changes = 0;                                                                                        ///< Calls of the hook.
  std::int32_t last = -1;                                                                                 ///< What it got last.
};

}  // namespace settings_test

#endif  // TPP_FIRMWARE_TESTS_SETTINGS_RIG_HPP_
