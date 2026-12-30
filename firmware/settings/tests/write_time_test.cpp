// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/write_time_test.cpp write_time_test.cpp: the waiting
 * time of the allowance over restarts, and changes that did not reach the flash: they
 * cost nothing. @ingroup fw_settings */
#include "settings_rig.hpp"

using namespace settings_test;
using tpp::fw::kWriteEveryMs;
using tpp::fw::kWritesAtOnce;
using tpp::fw::WriteBudget;

namespace {
/// How many writes are left; it takes them.
std::uint32_t Left(WriteBudget& b) {
  std::uint32_t n = 0;
  while (n < 100 && b.take(1)) {
    ++n;
  }
  return n;
}
/// How many changes of the limit are kept before one is refused.
std::uint32_t Spend(Settings& s) {
  std::uint32_t kept = 0;
  while (kept < 100 && s.write(kLimit, Unsigned(1000 + s.number(kLimit))).ok()) {
    ++kept;
  }
  return kept;
}

TEST(WriteTime, RunningTimeAddsUpOverRestartsAndCrashes) {
  sim::reset();
  WriteBudget first;
  first.clock(0);
  EXPECT_EQ(Left(first), kWritesAtOnce);
  std::uint32_t got = 0;
  for (int i = 0; i < 12; ++i) {  // 12 runs of 25 s: 5 minutes
    if (i % 2 != 0) {
      sim::crash();
    }
    sim::warm_restart();
    WriteBudget run;
    run.clock(500);  // the clock starts again near 0
    run.clock(500 + 12'000);
    run.clock(500 + 25'000);
    got += Left(run);
  }
  EXPECT_EQ(got, 5u);
}

TEST(WriteTime, ARestartGivesNothingForFree) {
  sim::reset();
  WriteBudget first;
  first.clock(0);
  EXPECT_EQ(Left(first), kWritesAtOnce);
  first.clock(kWriteEveryMs - 1);
  for (int i = 0; i < 100; ++i) {
    sim::warm_restart();
    WriteBudget run;
    run.clock(static_cast<std::uint64_t>(i) *
              1'000'000);  // where the clock starts counts for nothing
    ASSERT_FALSE(run.take(1)) << i;
  }
  WriteBudget last;
  last.clock(7);
  last.clock(8);
  EXPECT_EQ(Left(last), 1u);
}

TEST(WriteTime, TheTimeIsAskedForOnlyWhileWritesAreMissing) {
  sim::reset();
  WriteBudget b;
  EXPECT_EQ(b.due(), UINT64_MAX);
  b.clock(100);
  EXPECT_EQ(b.due(), UINT64_MAX);
  EXPECT_TRUE(b.take(1));
  EXPECT_EQ(b.due(), 100 + tpp::fw::kNoteEveryMs);
  b.clock(100 + kWriteEveryMs);
  EXPECT_EQ(b.due(), UINT64_MAX);
}

TEST(WriteTime, ANoteWithATimeThatCannotBeIsNotTrusted) {
  sim::reset();
  WriteBudget first;
  first.clock(0);
  EXPECT_TRUE(first.take(2));
  first.clock(59'000);
  for (std::uint32_t at = 0; at < sizeof(tpp::fw::RetainedWrites); ++at) {
    sim::retained()[tpp::fw::kWritesOffset + at] ^= 0x10u;
    WriteBudget later;
    EXPECT_EQ(Left(later), kWritesAtOnce) << at;
    first.clock(59'001 + at);  // a good note again
  }
}

TEST(WriteTime, AFullStoreCostsNothing) {
  Rig r;
  const std::byte one{1};
  std::uint32_t key = tpp::fw::kFirstAppKey;
  sim::store_keep_room(false);  // an older firmware filled it
  while (r.store.save(key, {&one, 1}).ok()) {
    ++key;
  }
  for (int i = 0; i < 40; ++i) {
    ASSERT_STREQ(r.settings.write(kLevel, Signed(i)).text, "the store is full");
    ASSERT_STREQ(r.settings.write(kSettingClaimHold, Unsigned(2000 + i)).text,
                 "the store is full");
  }
  EXPECT_EQ(r.settings.number(kLevel), -5);
  EXPECT_EQ(r.settings.number(kSettingClaimHold), 5000);
  ASSERT_TRUE(r.store.erase(tpp::fw::kFirstAppKey).ok());
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce);
}

TEST(WriteTime, AStoreThatDoesNotAnswerCostsNothing) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  for (int i = 0; i < 40; ++i) {
    SettingValue v;
    sim::store_refuse(TPP_LINK_E_IO);
    EXPECT_STREQ(r.settings.write(kLevel, Signed(4)).text,
                 "the store failed");  // nothing was tried
    EXPECT_STREQ(r.settings.write(kSettingClaimHold, Unsigned(3000)).text,
                 "the store failed");
    EXPECT_EQ(r.settings.reset().code, code::kInternal);
    sim::store_refuse(0);
    EXPECT_TRUE(r.settings.read(kLevel, v).ok());
    EXPECT_EQ(v.number, 3);
  }
  EXPECT_EQ(Spend(r.settings), kWritesAtOnce - 2);
}

}  // namespace
