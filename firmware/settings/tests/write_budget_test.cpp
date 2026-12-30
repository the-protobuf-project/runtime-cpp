// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/write_budget_test.cpp write_budget_test.cpp: how often
 * settings may write the flash: sixteen at once, then one a minute, over a restart too,
 * and what costs nothing. @ingroup fw_settings */
#include "settings_rig.hpp"

using namespace settings_test;
using tpp::fw::kWriteEveryMs;
using tpp::fw::kWritesAtOnce;
using tpp::fw::WriteBudget;

namespace {
/// Writes other values until one is refused; how many were kept.
std::uint32_t Spend(Settings& s) {
  std::uint32_t kept = 0;
  while (kept < 100 && s.write(kLimit, Unsigned(1000 + s.number(kLimit))).ok()) {
    ++kept;
  }
  return kept;
}

TEST(WriteBudget, SixteenAtOnceAndThenOneAMinute) {
  Rig r;
  r.settings.clock(5000);
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce);
  const std::int64_t holds = r.settings.number(kLimit);
  const std::uint32_t steps = sim::store_steps();
  const int changes = r.changes;
  const Ending e = r.settings.write(kLimit, Unsigned(7));
  EXPECT_EQ(e.code, code::kResourceExhausted);
  EXPECT_STREQ(e.text, "wait: one write a minute");
  EXPECT_EQ(r.settings.write(kSettingClaimHold, Unsigned(2000)).code,
            code::kResourceExhausted);
  EXPECT_EQ(r.settings.reset().code, code::kResourceExhausted);
  EXPECT_EQ(r.settings.number(kLimit),
            holds);  // the old value holds, and nobody hears of a change
  EXPECT_EQ(r.changes, changes);
  EXPECT_EQ(r.settings.number(kSettingClaimHold), 5000);
  EXPECT_EQ(sim::store_steps(), steps);
  r.settings.clock(5000 + kWriteEveryMs - 1);
  EXPECT_EQ(Spend(r.settings), 0u);
  r.settings.clock(5000 + kWriteEveryMs);
  EXPECT_EQ(Spend(r.settings), 1u);
  r.settings.clock(5000 + 4 * kWriteEveryMs + 1);
  EXPECT_EQ(Spend(r.settings), 3u);
  r.settings.clock(UINT64_MAX);
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce);  // never more than that
}

TEST(WriteBudget, AnEqualValueARefusedOneAndAnEmptyResetCostNothing) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  for (int i = 0; i < 50; ++i) {
    ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
    ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
    ASSERT_EQ(r.settings.write(kLevel, Signed(101)).code, code::kOutOfRange);
    ASSERT_EQ(r.settings.write(77, Signed(1)).code, code::kNotFound);
  }
  ASSERT_TRUE(r.settings.reset().ok());  // two values, one write
  for (int i = 0; i < 50; ++i) {
    ASSERT_TRUE(r.settings.reset().ok());
  }
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce - 3);
  ASSERT_TRUE(r.settings.write(kLimit, Unsigned(r.settings.number(kLimit)))
                  .ok());  // equal: also with nothing left
}

TEST(WriteBudget, AResetCostsOneAlsoWithAHoldTime) {
  Rig r;
  r.settings.clock(0);
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce - 1);
  EXPECT_EQ(r.settings.reset().code, code::kResourceExhausted);
  EXPECT_TRUE(sim::store_has(tpp::fw::kKeySettings) &&
              sim::store_has(tpp::fw::kKeyClaimHold));
  EXPECT_EQ(r.settings.number(kSettingClaimHold), 2000);
  r.settings.clock(kWriteEveryMs);  // one is left, and the reset removes two values
  EXPECT_TRUE(r.settings.reset().ok());
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeySettings) ||
               sim::store_has(tpp::fw::kKeyClaimHold));
  EXPECT_EQ(Spend(r.settings), 0u);
}

TEST(WriteBudget, ARestartOrACrashGivesNothingBackAndAPowerLossDoes) {
  Rig r;
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce);
  ASSERT_EQ(tpp_hw_restart(), TPP_LINK_OK);
  sim::warm_restart();
  Settings second(r.store, kRows);
  second.clock(0);
  EXPECT_EQ(Spend(second), 0u);
  sim::crash();
  sim::warm_restart();
  Settings third(r.store, kRows);
  third.clock(0);
  third.clock(std::uint64_t{2} * kWriteEveryMs);
  EXPECT_EQ(Spend(third), 2u);
  sim::power_loss();  // the memory of the note was off
  Settings fourth(r.store, kRows);
  EXPECT_EQ(Spend(fourth), kWritesAtOnce);
}

TEST(WriteBudget, APowerCutInAWriteHasPaidForIt) {
  Rig r;
  sim::store_cut_after(2);
  EXPECT_EQ(r.settings.write(kLevel, Signed(1)).code, code::kInternal);
  sim::store_power_on();
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce - 1);
}

TEST(WriteBudget, WithNoRoomForTheNoteOnlyAStartByHandHasTheAllowance) {
  for (const std::uint32_t size : {0u, 64u, 71u}) {
    sim::reset();
    sim::set_retained_size(size);
    WriteBudget first;
    EXPECT_TRUE(first.take(kWritesAtOnce)) << size;
    EXPECT_FALSE(first.take(1)) << size;
    ASSERT_EQ(tpp_hw_restart(), TPP_LINK_OK);
    sim::warm_restart();
    WriteBudget again;
    again.clock(0);
    EXPECT_FALSE(again.take(1)) << size;
    again.clock(kWriteEveryMs);
    EXPECT_TRUE(again.take(1)) << size;
  }
}

TEST(WriteBudget, ADamagedNoteIsNotTrusted) {
  sim::reset();
  WriteBudget first;
  ASSERT_TRUE(first.take(3));
  sim::retained()[tpp::fw::kWritesOffset] = 9;  // the check value does not fit
  WriteBudget later;
  EXPECT_FALSE(later.take(kWritesAtOnce + 1));
  EXPECT_TRUE(later.take(kWritesAtOnce));
}

TEST(WriteBudget, TheClaimIsNeverBlocked) {
  Rig r;
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce);
  EXPECT_TRUE(r.claim.give_up());
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyOwner));
  EXPECT_EQ(r.claim.claim(), tpp::fw::ClaimResult::Claimed);
  EXPECT_TRUE(sim::store_has(tpp::fw::kKeyOwner));
}

}  // namespace
