// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/settings_fault_test.cpp settings_fault_test.cpp: what
 * the settings do with a store that fails, a value of a newer firmware and a reset that
 * is cut; and the factory reset: giving the claim up. @ingroup fw_settings */
#include "settings_rig.hpp"

using namespace settings_test;
using tpp::fw::kKeyClaimHold;
using tpp::fw::kKeyOwner;
using tpp::fw::kKeySettings;

namespace {
/// Keeps one byte under key in a record of format 2, with a good check value: what a
/// newer firmware may write.
void Newer(std::uint32_t key) {
  std::byte raw[8]{std::byte{2}, std::byte{0x55}, std::byte{0x66}, std::byte{0x77}};
  const std::uint32_t crc = tpp::fw::Crc32({raw, 4});
  for (int i = 0; i < 4; ++i) {
    raw[4 + i] = static_cast<std::byte>((crc >> (8 * i)) & 0xFFu);
  }
  ASSERT_EQ(tpp_hw_store_put(key, raw, sizeof raw), TPP_LINK_OK);
}
/// Fills a device with the settings of an owner.
void Fill(Rig& r) {
  ASSERT_TRUE(r.settings.write(kKey, Bytes("hunter2")).ok());
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
}

TEST(SettingsFault, ADamagedHoldTimeIsOneFailureHoweverOftenItIsRead) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  ASSERT_TRUE(sim::store_damage(kKeyClaimHold, 2));
  tpp::fw::Claim claim(r.store, r.button);
  Settings later(r.store, kRows);
  later.claim_by(claim);
  SettingValue v;
  for (int i = 0; i < 20; ++i) {
    EXPECT_EQ(later.read(kSettingClaimHold, v).code, code::kDataLoss);
    EXPECT_EQ(v.number, 5000);
    EXPECT_EQ(later.number(kSettingClaimHold), 5000);
  }
  EXPECT_EQ(r.store.failures(), 1u);
  EXPECT_TRUE(later.write(kSettingClaimHold, Unsigned(5000))
                  .ok());  // equal to the default, and yet it repairs
  EXPECT_TRUE(later.read(kSettingClaimHold, v).ok());
}

TEST(SettingsFault, AStoreThatFailsLeavesTheKnownValuesAndIsAskedAgainOnlyByAHost) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(r.settings.write(kLevel, Signed(4)).code, code::kInternal);
  EXPECT_EQ(r.settings.number(kLevel), 3);
  const std::uint32_t failures = r.store.failures();
  for (int i = 0; i < 20; ++i) {
    EXPECT_EQ(r.settings.number(kLevel), 3);
  }
  EXPECT_EQ(r.store.failures(), failures);
  SettingValue v;
  EXPECT_EQ(r.settings.read(kLevel, v).code, code::kInternal);
  EXPECT_EQ(v.number, 3);
  sim::store_refuse(0);
  EXPECT_TRUE(r.settings.read(kLevel, v).ok());
  EXPECT_EQ(v.number, 3);
}

TEST(SettingsFault, ARecordOfANewerFirmwareIsKeptUntilAReset) {
  Rig r;
  Newer(kKeySettings);
  Newer(kKeyClaimHold);
  tpp::fw::Claim claim(r.store, r.button);  // the next start, with an older program
  Settings later(r.store, kRows);
  later.claim_by(claim);
  const std::uint32_t steps = sim::store_steps();
  SettingValue v;
  for (const auto& [number, value] :
       {std::pair{kLevel, Signed(3)}, std::pair{kSettingClaimHold, Unsigned(2000)}}) {
    const Ending e = later.read(number, v);
    EXPECT_EQ(e.code, code::kFailedPrecondition);
    EXPECT_STREQ(e.text, "kept by newer firmware");
    EXPECT_EQ(later.write(number, value).code, code::kFailedPrecondition);
    EXPECT_EQ(later.write(number, v).code, code::kFailedPrecondition);  // the default too
  }
  EXPECT_EQ(later.number(kLevel), -5);
  EXPECT_EQ(sim::store_steps(), steps);
  EXPECT_EQ(r.store.failures(), 0u);
  ASSERT_TRUE(later.reset().ok());
  EXPECT_FALSE(sim::store_has(kKeySettings) || sim::store_has(kKeyClaimHold));
  EXPECT_TRUE(later.write(kLevel, Signed(3)).ok());
  EXPECT_TRUE(later.write(kSettingClaimHold, Unsigned(2000)).ok());
}

TEST(SettingsFault, AResetThatIsCutBetweenItsTwoValuesSaysSoAndIsFinishedByTheNext) {
  Rig r;
  Fill(r);
  sim::store_cut_after(1);
  const Ending e = r.settings.reset();
  EXPECT_EQ(e.code, code::kInternal);
  EXPECT_STREQ(e.text, "reset only in part");
  EXPECT_EQ(r.settings.number(kLevel), -5);
  EXPECT_EQ(r.last, 0);  // the application hears of it
  sim::store_power_on();
  EXPECT_FALSE(sim::store_has(kKeySettings));
  EXPECT_TRUE(sim::store_has(kKeyClaimHold));
  EXPECT_TRUE(r.settings.reset().ok());
  EXPECT_FALSE(sim::store_has(kKeyClaimHold));
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_STREQ(r.settings.reset().text, "maybe done: store failed");  // nobody can look
}

TEST(FactoryReset, APowerLossAtAnyStepNeverLeavesTheSecretsWithoutTheirOwner) {
  bool whole = false;
  bool partly = false;
  for (std::uint32_t cut = 0; !whole; ++cut) {
    Rig r;
    Fill(r);
    sim::store_cut_after(cut);
    whole = r.claim.give_up();
    EXPECT_EQ(r.claim.claimed(), !whole) << cut;
    sim::power_loss();
    const bool owner = sim::store_has(kKeyOwner);
    const bool settings = sim::store_has(kKeySettings);
    EXPECT_TRUE(owner || (!settings && !sim::store_has(kKeyClaimHold))) << cut;
    partly = partly || (owner && !settings);
    Settings later(r.store, kRows);
    EXPECT_EQ(later.value(kKey).size, settings ? 7 : 0) << cut;
    ASSERT_LT(cut, 100u);
  }
  EXPECT_TRUE(partly);  // an owned device with default settings
}

TEST(FactoryReset,
     IsRefusedWhenTheSettingsCannotBeErasedAndGoesOnWithDefaultsWhenTheFlagCannot) {
  Rig r;
  Fill(r);
  const int changes = r.changes;
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_FALSE(r.claim.give_up());
  sim::store_refuse(0);
  EXPECT_TRUE(r.claim.claimed() && sim::store_has(kKeyOwner) &&
              sim::store_has(kKeySettings));
  EXPECT_EQ(r.changes, changes);
  EXPECT_EQ(r.settings.number(kLevel), 3);
  sim::store_cut_after(1);  // the settings go, the rest does not
  EXPECT_FALSE(r.claim.give_up());
  EXPECT_TRUE(r.claim.claimed());
  EXPECT_EQ(r.settings.number(kLevel),
            -5);  // the running program does not go on with what the flash has not
  EXPECT_EQ(r.settings.value(kKey).size, 0);
  EXPECT_EQ(r.changes, changes + 1);
}

}  // namespace
