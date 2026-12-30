// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/settings/tests/settings_store_test.cpp settings_store_test.cpp: the settings when the store fails: power loss at each flash step, a full store, a damaged record, and records that another program wrote. @ingroup fw_settings */
#include <initializer_list>

#include "settings_rig.hpp"

using namespace settings_test;

namespace {
/// Keeps raw bytes as the record of the settings.
void Raw(tpp::fw::Store& store, std::initializer_list<int> bytes) {
  std::byte b[64];
  std::size_t n = 0;
  for (const int x : bytes) {
    b[n++] = static_cast<std::byte>(x);
  }
  ASSERT_TRUE(store.save(tpp::fw::kKeySettings, {b, n}).ok());
}

TEST(SettingsStore, APowerCutAtAnyStepLeavesTheOldValuesOrTheNew) {
  bool whole = false;
  for (std::uint32_t cut = 0; !whole; ++cut) {
    Rig r;
    ASSERT_TRUE(r.settings.write(kLevel, Signed(11)).ok());
    ASSERT_TRUE(r.settings.write(kName, Bytes("old")).ok());
    sim::store_cut_after(cut);
    const Ending e = r.settings.write(kLevel, Signed(22));
    whole = !sim::store_cut();
    EXPECT_EQ(e.ok(), whole) << cut;  // OK is said only for a value that is in the flash
    if (!whole) {
      EXPECT_EQ(e.code, code::kInternal);
      EXPECT_EQ(r.settings.changed(), kLevel) << "the event of the first write";
      SettingValue v;
      EXPECT_EQ(r.settings.read(kLevel, v).code, code::kInternal);  // the store does not answer: said, and no stop
    }
    sim::power_loss();
    Settings later(r.store, kRows);
    SettingValue v;
    ASSERT_TRUE(later.read(kLevel, v).ok()) << cut;
    EXPECT_TRUE(v.number == 22 || (!whole && v.number == 11)) << cut;
    EXPECT_TRUE(later.value(kName) == Bytes("old")) << cut;
    ASSERT_LT(cut, 2000u);
  }
}

TEST(SettingsStore, AFullStoreSaysSoAndTheOldValueHolds) {
  Rig r;
  std::byte one{1};
  sim::store_keep_room(false);  // an older firmware filled it
  for (std::uint32_t key = tpp::fw::kFirstAppKey; r.store.save(key, {&one, 1}).ok(); ++key) {}
  const Ending e = r.settings.write(kLevel, Signed(1));
  EXPECT_EQ(e.code, code::kResourceExhausted);
  EXPECT_STREQ(e.text, "the store is full");
  EXPECT_EQ(r.settings.write(kSettingClaimHold, Unsigned(2000)).code, code::kResourceExhausted);
  EXPECT_EQ(r.settings.number(kLevel), -5);
  EXPECT_EQ(r.changes, 0);
  ASSERT_TRUE(r.store.erase(tpp::fw::kFirstAppKey).ok());
  EXPECT_TRUE(r.settings.write(kLevel, Signed(1)).ok());
}

TEST(SettingsStore, ADamagedRecordIsSaidGivesTheDefaultsAndIsRepairedByAWrite) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(50)).ok());
  ASSERT_TRUE(sim::store_damage(tpp::fw::kKeySettings, 3));
  Settings later(r.store, kRows);
  SettingValue v;
  const Ending e = later.read(kLevel, v);
  EXPECT_EQ(e.code, code::kDataLoss);
  EXPECT_EQ(v.number, -5);
  EXPECT_EQ(later.failures(), 1u);
  ASSERT_TRUE(later.write(kOn, Flag(false)).ok());
  EXPECT_TRUE(later.read(kLevel, v).ok());
  EXPECT_EQ(v.number, -5);
  ASSERT_TRUE(sim::store_damage(tpp::fw::kKeySettings, 3));
  Settings again(r.store, kRows);
  ASSERT_TRUE(again.reset().ok());  // a reset repairs too
  EXPECT_TRUE(again.read(kLevel, v).ok());
}

TEST(SettingsStore, AStoreThatDoesNotAnswerLosesNothing) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(50)).ok());
  ASSERT_TRUE(r.settings.write(kLimit, Unsigned(60)).ok());
  Settings later(r.store, kRows);
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(later.write(kLevel, Signed(1)).code, code::kInternal);
  EXPECT_EQ(later.reset().code, code::kInternal);
  sim::store_refuse(TPP_LINK_E_UNSUPPORTED);
  EXPECT_FALSE(later.write(kLevel, Signed(1)).ok());
  EXPECT_EQ(r.settings.write(kLevel, Signed(1)).code, code::kUnimplemented);  // it knows its record
  sim::store_refuse(0);
  ASSERT_TRUE(later.write(kLevel, Signed(2)).ok());  // it reads the record first
  EXPECT_EQ(later.number(kLimit), 60);
}

TEST(SettingsStore, ARecordOfAnotherProgramIsReadFieldByField) {
  Rig r;
  // level 200 (outside), an unknown number 7 (fixed32), on = 0, limit as bytes (another type), level 9 last
  Raw(r.store, {0x08, 0xC8, 0x01, 0x3D, 1, 2, 3, 4, 0x18, 0x00, 0xC2, 0x02, 0x01, 0x55});
  Settings a(r.store, kRows);
  SettingValue v;
  EXPECT_TRUE(a.read(kLevel, v).ok());
  EXPECT_EQ(v.number, -5);
  EXPECT_EQ(a.number(kOn), 0);
  EXPECT_EQ(a.number(kLimit), 10);
  ASSERT_TRUE(a.write(kLevel, Signed(9)).ok());
  Settings b(r.store, kRows);
  EXPECT_EQ(b.number(kLevel), 9);
  EXPECT_EQ(b.number(kOn), 0);
  EXPECT_EQ(b.failures(), 0u);
}

TEST(SettingsStore, BytesThatAreNoMessageAreDamage) {
  Rig r;
  for (const std::initializer_list<int> bad : {std::initializer_list<int>{0x08},
                                               {0x08, 0xFF},
                                               {0x0A, 0x05, 1},
                                               {0x0B},
                                               {0x00, 0x01},
                                               {0x08, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F},
                                               {0x0A, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01}}) {
    Raw(r.store, bad);
    Settings s(r.store, kRows);
    SettingValue v;
    EXPECT_EQ(s.read(kLevel, v).code, code::kDataLoss) << bad.size();
    EXPECT_EQ(v.number, -5);
  }
}

TEST(SettingsStore, TooManySettingsForOneRecordAreSaid) {
  sim::reset();
  tpp::fw::Store store;
  SettingRow rows[14];
  for (std::size_t i = 0; i < std::size(rows); ++i) {
    rows[i] = {static_cast<std::int32_t>(100 + i), SettingKind::Bytes, false, 0, 16, 0};
  }
  Settings s(store, rows);
  std::size_t kept = 0;
  while (kept < std::size(rows) && s.write(rows[kept].number, Bytes("0123456789abcdef")).ok()) {
    ++kept;
  }
  EXPECT_EQ(kept, 12u);  // 19 bytes each, 234 in all
  EXPECT_EQ(s.write(rows[12].number, Bytes("0123456789abcdef")).code, code::kResourceExhausted);
  EXPECT_TRUE(s.value(rows[11].number) == Bytes("0123456789abcdef"));
}

}  // namespace
