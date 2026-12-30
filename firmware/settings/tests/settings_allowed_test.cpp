// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/settings/tests/settings_allowed_test.cpp settings_allowed_test.cpp: the application's word on a change: a combination that no range can say is refused, in a write, in a reset and in what the store holds. @ingroup fw_settings */
#include "settings_rig.hpp"

using namespace settings_test;
using tpp::fw::NextSettings;

namespace {
/// An application that wants the level below the limit.
struct Owner {
  Settings* settings = nullptr;  ///< The settings, to read and to try to change them.
  int asked = 0;                 ///< How many times it was asked.
  std::int64_t held = 0;         ///< The level that held while it was asked.
  std::uint8_t inside = 0;       ///< What a change from inside the question got.
  bool strict = false;           ///< It refuses everything.
  /// The question.
  static bool Ask(void* self, const NextSettings& next) {
    auto& o = *static_cast<Owner*>(self);
    ++o.asked;
    o.held = o.settings->number(kLevel);
    o.inside = o.settings->write(kLevel, Signed(o.asked)).code;
    EXPECT_EQ(o.settings->reset().code, code::kFailedPrecondition);
    EXPECT_EQ(next.value(99).kind, SettingKind::None);
    return !o.strict && next.number(kLevel) < next.number(kLimit);
  }
  /// Joins the application to s.
  void join(Settings& s) {
    settings = &s;
    s.allow_by(&Owner::Ask, this);
  }
};

TEST(SettingsAllowed, ANoRefusesTheWriteAndNothingIsWritten) {
  Rig r;
  Owner o;
  o.join(r.settings);
  ASSERT_TRUE(r.settings.write(kLevel, Signed(9)).ok());  // the limit is 10
  EXPECT_EQ(o.held, -5);                                  // the old value holds while it is asked
  EXPECT_EQ(o.inside, code::kFailedPrecondition);
  const std::uint32_t steps = sim::store_steps();
  const Ending e = r.settings.write(kLevel, Signed(10));
  EXPECT_EQ(e.code, code::kFailedPrecondition);
  EXPECT_STREQ(e.text, "the device refuses it");
  EXPECT_EQ(r.settings.write(kLimit, Unsigned(9)).code, code::kFailedPrecondition);
  EXPECT_EQ(r.settings.number(kLevel), 9);
  EXPECT_EQ(r.settings.number(kLimit), 10);
  EXPECT_EQ(sim::store_steps(), steps);
  EXPECT_EQ(r.changes, 1);
  EXPECT_TRUE(r.settings.write(kLimit, Unsigned(20)).ok());
  EXPECT_TRUE(r.settings.write(kLevel, Signed(10)).ok());
}

TEST(SettingsAllowed, IsNotAskedAboutABadAnEqualOrAnotherValueAndCostsNoWrite) {
  Rig r;
  Owner o;
  o.join(r.settings);
  ASSERT_TRUE(r.settings.write(kLevel, Signed(9)).ok());
  const int asked = o.asked;
  EXPECT_EQ(r.settings.write(kLevel, Signed(101)).code, code::kOutOfRange);
  EXPECT_TRUE(r.settings.write(kLevel, Signed(9)).ok());
  EXPECT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());  // the library's own
  EXPECT_EQ(o.asked, asked);
  for (int i = 0; i < 50; ++i) {
    ASSERT_EQ(r.settings.write(kLevel, Signed(50)).code, code::kFailedPrecondition);
  }
  EXPECT_TRUE(r.settings.write(kLevel, Signed(8)).ok());
}

TEST(SettingsAllowed, AResetIsNotAskedAboutAndAlwaysWorks) {
  Rig r;
  Owner o;
  o.join(r.settings);
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  const int asked = o.asked;
  o.strict = true;  // not even the defaults
  EXPECT_TRUE(r.settings.reset().ok());
  EXPECT_EQ(o.asked, asked);
  EXPECT_EQ(r.settings.number(kLevel), -5);
  EXPECT_EQ(r.settings.number(kSettingClaimHold), 5000);
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeySettings));
  std::byte newer[8]{std::byte{2}, std::byte{1}, std::byte{0x66}, std::byte{0x77}};  // a record of a later format
  const std::uint32_t crc = tpp::fw::Crc32({newer, 4});
  for (int i = 0; i < 4; ++i) {
    newer[4 + i] = static_cast<std::byte>((crc >> (8 * i)) & 0xFFu);
  }
  ASSERT_EQ(tpp_hw_store_put(tpp::fw::kKeySettings, newer, sizeof newer), TPP_LINK_OK);
  o.join(r.settings);
  EXPECT_STREQ(r.settings.write(kLevel, Signed(3)).text, "kept by newer firmware");
  EXPECT_TRUE(r.settings.reset().ok());
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeySettings));
}

TEST(SettingsAllowed, TwoLinkedSettingsNeedAnOrder) {
  Rig r;
  Owner o;
  o.join(r.settings);  // the level must be below the limit, which is 10
  EXPECT_STREQ(r.settings.write(kLevel, Signed(50)).text, "the device refuses it");
  EXPECT_TRUE(r.settings.write(kLimit, Unsigned(60)).ok());
  EXPECT_TRUE(r.settings.write(kLevel, Signed(50)).ok());
  EXPECT_EQ(r.settings.write(kLimit, Unsigned(20)).code, code::kFailedPrecondition);  // and back: the level first
  EXPECT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  EXPECT_TRUE(r.settings.write(kLimit, Unsigned(20)).ok());
}

TEST(SettingsAllowed, ARefusedCombinationInTheStoreGivesAllDefaultsAtTheNextStart) {
  Rig r;  // an older program, which has no such rule
  ASSERT_TRUE(r.settings.write(kLevel, Signed(50)).ok());
  ASSERT_TRUE(r.settings.write(kName, Bytes("lamp")).ok());
  sim::power_loss();
  Settings later(r.store, kRows);
  Owner o;
  o.join(later);
  SettingValue v;
  EXPECT_TRUE(later.read(kLevel, v).ok());
  EXPECT_EQ(v.number, -5);
  EXPECT_EQ(later.value(kName).size, 0);              // every setting, not only the two
  EXPECT_EQ(o.asked, 1);                              // once a start
  EXPECT_EQ(later.failures(), 0u);                    // the store is good
  ASSERT_TRUE(later.write(kLevel, Signed(-5)).ok());  // the value that holds, but not what the flash has: it is written
  Settings after(r.store, kRows);                     // without the rule
  EXPECT_EQ(after.number(kLevel), -5);
  EXPECT_EQ(after.value(kName).size, 0);
}

TEST(SettingsAllowed, APowerCutInAnAllowedWriteLeavesAnAllowedCombination) {
  bool whole = false;
  for (std::uint32_t cut = 0; !whole; ++cut) {
    Rig r;
    Owner o;
    o.join(r.settings);
    ASSERT_TRUE(r.settings.write(kLimit, Unsigned(60)).ok());
    sim::store_cut_after(cut);
    whole = r.settings.write(kLevel, Signed(50)).ok();
    sim::power_loss();
    Settings later(r.store, kRows);
    Owner again;
    again.join(later);
    EXPECT_EQ(later.number(kLimit), 60) << cut;
    EXPECT_TRUE(later.number(kLevel) == 50 || (!whole && later.number(kLevel) == -5)) << cut;
    ASSERT_LT(cut, 2000u);
  }
}

}  // namespace
