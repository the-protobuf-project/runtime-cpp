// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/settings_test.cpp settings_test.cpp: the settings over
 * the simulated store: defaults, checks, the record, secrets, the hold time of the claim,
 * and reset. @ingroup fw_settings */
#include <cstring>

#include "settings_rig.hpp"

using namespace settings_test;

namespace {

TEST(Settings, StartWithTheDefaultsInTheOrderOfTheNumbers) {
  Rig r;
  EXPECT_EQ(r.settings.after(0), kLevel);
  EXPECT_EQ(r.settings.after(kLevel), kOn);
  EXPECT_EQ(r.settings.after(kKey), kSettingClaimHold);
  EXPECT_EQ(r.settings.after(kSettingClaimHold), 0);
  EXPECT_EQ(r.settings.after(INT32_MAX), 0);
  EXPECT_EQ(Settings(r.store, kRows).after(kKey), 0);  // no claim, no hold time
  EXPECT_EQ(r.settings.number(kLevel), -5);
  EXPECT_EQ(r.settings.number(kOn), 1);
  EXPECT_EQ(r.settings.number(kSettingClaimHold), 5000);
  EXPECT_EQ(r.settings.value(99).kind, SettingKind::None);
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeySettings));  // reading writes nothing
}

TEST(Settings, AWriteIsKeptOverAPowerCutAndOnlyWhatWasWrittenIsStored) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(-100)).ok());
  ASSERT_TRUE(r.settings.write(kLimit, Unsigned(4294967295)).ok());
  ASSERT_TRUE(r.settings.write(kOn, Flag(false)).ok());
  ASSERT_TRUE(r.settings.write(kName, Bytes("abc")).ok());
  sim::power_loss();
  Settings later(r.store, kRows);
  EXPECT_EQ(later.number(kLevel), -100);
  EXPECT_EQ(later.number(kLimit), 4294967295);
  EXPECT_EQ(later.number(kOn), 0);
  EXPECT_TRUE(later.value(kName) == Bytes("abc"));
  SettingRow other[std::size(kRows)];
  for (std::size_t i = 0; i < std::size(kRows); ++i) {
    other[i] = kRows[i];
  }
  other[0].fallback = 7;  // an update with other defaults
  other[2].fallback = 77;
  ASSERT_TRUE(r.settings.reset().ok());
  ASSERT_TRUE(
      r.settings.write(kLevel, Signed(-5)).ok());  // the value of the default, written
  Settings updated(r.store, other);
  EXPECT_EQ(updated.number(kLevel), -5);
  EXPECT_EQ(updated.number(kLimit), 77);  // never written: the new default
}

TEST(Settings, WrongNumbersTypesAndRangesAreRefusedAndNothingIsWritten) {
  Rig r;
  const std::uint32_t steps = sim::store_steps();
  for (const std::int32_t n : {0, -1, 2, 99, 19001, INT32_MAX, INT32_MIN}) {
    EXPECT_EQ(r.settings.write(n, Signed(1)).code, code::kNotFound) << n;
  }
  EXPECT_EQ(r.settings.write(kLevel, SettingValue{}).code, code::kInvalidArgument);
  EXPECT_EQ(r.settings.write(kLevel, Unsigned(1)).code, code::kInvalidArgument);
  EXPECT_EQ(r.settings.write(kOn, Signed(1)).code, code::kInvalidArgument);
  EXPECT_EQ(r.settings.write(kName, Flag(true)).code, code::kInvalidArgument);
  for (const std::int64_t n : {-101, 101}) {
    EXPECT_EQ(r.settings.write(kLevel, Signed(n)).code, code::kOutOfRange) << n;
  }
  for (const std::int64_t n :
       {std::int64_t{-1}, std::int64_t{4294967296}, INT64_MAX, INT64_MIN}) {
    EXPECT_EQ(r.settings.write(kLimit, Unsigned(n)).code, code::kOutOfRange) << n;
  }
  EXPECT_EQ(r.settings.write(kName, Bytes("123456789")).code,
            code::kOutOfRange);                                             // at most 8
  EXPECT_EQ(r.settings.write(kKey, Bytes("123")).code, code::kOutOfRange);  // at least 4
  for (const std::int64_t n : {0, 999, 60001}) {
    EXPECT_EQ(r.settings.write(kSettingClaimHold, Unsigned(n)).code, code::kOutOfRange)
        << n;
  }
  EXPECT_EQ(sim::store_steps(), steps);
  EXPECT_EQ(r.settings.changed(), 0);
  EXPECT_EQ(r.changes, 0);
}

TEST(Settings, ASecretIsKeptAndNeverTold) {
  Rig r;
  ASSERT_TRUE(r.settings.secret(kKey));
  ASSERT_TRUE(r.settings.write(kKey, Bytes("hunter2")).ok());
  SettingValue out;
  const Ending e = r.settings.read(kKey, out);
  EXPECT_EQ(e.code, code::kPermissionDenied);
  EXPECT_TRUE(out == SettingValue{});
  EXPECT_EQ(r.settings.changed(), 0);                       // no event
  EXPECT_TRUE(r.settings.value(kKey) == Bytes("hunter2"));  // the application has it
  EXPECT_EQ(r.changes, 1);
  ASSERT_TRUE(r.settings.reset().ok());
  EXPECT_EQ(r.settings.changed(), 0);
  EXPECT_EQ(r.settings.value(kKey).size, 0);
}

TEST(Settings, TheHoldTimeIsTheClaimsAndTheOwnerIsNeverReached) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(1000)).ok());
  EXPECT_EQ(r.claim.hold_ms(), 1000u);
  EXPECT_EQ(r.settings.changed(), kSettingClaimHold);
  ASSERT_TRUE(r.settings.reset().ok());
  EXPECT_EQ(r.claim.hold_ms(), 5000u);
  EXPECT_TRUE(sim::store_has(tpp::fw::kKeyOwner));
  sim::power_loss();
  tpp::fw::Claim later(r.store, r.button);
  EXPECT_TRUE(later.claimed());
  Settings none(r.store, kRows);
  EXPECT_EQ(none.write(kSettingClaimHold, Unsigned(1000)).code,
            code::kNotFound);  // a device with no claim has no such setting
}

TEST(Settings, EachChangeIsToldOnceAndAnEqualValueIsNoChange) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(-5)).ok());  // the default
  EXPECT_EQ(r.settings.changed(), 0);
  ASSERT_TRUE(r.settings.write(kLimit, Unsigned(9)).ok());
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  const std::uint32_t steps = sim::store_steps();
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  EXPECT_EQ(sim::store_steps(), steps);  // no wear
  EXPECT_EQ(r.changes, 2);
  EXPECT_EQ(r.settings.changed(), kLevel);
  r.settings.told(kLevel);
  EXPECT_EQ(r.settings.changed(), kLimit);
  r.settings.told(kLimit);
  r.settings.told(99);
  EXPECT_EQ(r.settings.changed(), 0);
  ASSERT_TRUE(r.settings.reset().ok());
  EXPECT_EQ(r.settings.changed(), kLevel);
  EXPECT_EQ(r.last, 0);
}

}  // namespace
