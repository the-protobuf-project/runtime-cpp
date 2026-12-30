// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/settings_doubt_test.cpp settings_doubt_test.cpp: a store
 * that gives an error, and what the flash has then: the answer never says more than is
 * known, and a value that landed is told. @ingroup fw_settings */
#include <string>

#include "settings_rig.hpp"

using namespace settings_test;

namespace {
constexpr const char* kFailed = "the store failed";         ///< The old value holds.
constexpr const char* kMaybe = "maybe done: store failed";  ///< Nobody knows.
constexpr std::int64_t kFrom = 2000;                        ///< The value before.
/// The value that is written.
constexpr std::int64_t kTo = 3000;

/// What a program that starts now finds in the flash.
std::int64_t InFlash(Rig& r, std::int32_t number) {
  tpp::fw::Claim claim(r.store, r.button);
  Settings later(r.store, kRows);
  later.claim_by(claim);
  return later.number(number);
}
/// A device whose setting number has the value kFrom, and that was told.
void From(Rig& r, std::int32_t number) {
  ASSERT_TRUE(r.settings.write(number, Unsigned(kFrom)).ok());
  r.settings.told(number);
  r.changes = 0;
}
/// Checks the answer to a write of kTo, with the store working again: OK and "the store
/// failed" say what the flash has, and in the end the running program has the value of
/// the flash, and heard of it exactly when it is a new one.
void Check(Rig& r, std::int32_t number, const Ending& e) {
  const std::int64_t flash = InFlash(r, number);
  if (e.ok()) {
    EXPECT_EQ(flash, kTo);
  } else if (std::strcmp(e.text, kMaybe) != 0) {
    EXPECT_STREQ(e.text, kFailed);
    EXPECT_EQ(flash, kFrom);
  } else {
    EXPECT_EQ(r.settings.number(number),
              kFrom);  // the running program goes on with the old value
    EXPECT_EQ(r.changes, 0);
  }
  SettingValue v;
  EXPECT_TRUE(r.settings.read(number, v).ok());  // the host looks
  EXPECT_EQ(v.number, flash);
  EXPECT_EQ(r.settings.number(number), flash);
  EXPECT_EQ(r.changes, flash == kTo ? 1 : 0);
  EXPECT_EQ(r.settings.changed(), flash == kTo ? number : 0);  // the event waits
}

TEST(StoreDoubt, AnErrorAfterTheWorkIsCountedAndTheAnswerIsOk) {
  Rig r;
  const std::byte one{1};
  sim::store_fail_call(1, true);  // the store looks for an equal value first
  EXPECT_TRUE(r.store.save(tpp::fw::kFirstAppKey, {&one, 1}).ok());
  EXPECT_EQ(r.store.failures(), 1u);
  sim::store_fail_call(0, true);
  EXPECT_TRUE(r.store.erase(tpp::fw::kFirstAppKey).ok());
  EXPECT_EQ(r.store.failures(), 2u);
  sim::store_fail_call(1, false);
  EXPECT_FALSE(r.store.save(tpp::fw::kFirstAppKey, {&one, 1}).ok());
  EXPECT_EQ(r.store.look(tpp::fw::kFirstAppKey), tpp::fw::Found::Nothing);
}

TEST(SettingsDoubt, AnErrorAfterTheValueLandedIsAWrite) {
  for (const std::int32_t number : {kLimit, kSettingClaimHold}) {
    bool landed = false;
    bool came = true;
    for (std::uint32_t call = 0; came; ++call) {
      for (int mode = 0; mode < 8;
           ++mode) {  // 1 to 4 calls in a row fail, before or after their work
        const bool done = mode % 2 != 0;
        SCOPED_TRACE(std::to_string(number) + ", call " + std::to_string(call) +
                     ", mode " + std::to_string(mode));
        Rig r;
        From(r, number);
        const std::uint32_t failures = r.store.failures();
        sim::store_fail_call(call, done, static_cast<std::uint32_t>(1 + mode / 2));
        const Ending e = r.settings.write(number, Unsigned(kTo));
        came = sim::store_call_failed();
        sim::store_fail_call(UINT32_MAX, false);
        landed = landed || (e.ok() && r.store.failures() > failures);
        Check(r, number, e);
      }
      ASSERT_LT(call, 30u);
    }
    EXPECT_TRUE(landed);  // an error, and yet OK, because the store was read again
  }
}

TEST(SettingsDoubt, APowerCutAtEachStepIsNotCalledTheOldValue) {
  for (const std::int32_t number : {kLimit, kSettingClaimHold}) {
    bool late = false;
    bool whole = false;
    for (std::uint32_t cut = 0; !whole; ++cut) {
      SCOPED_TRACE(std::to_string(number) + ", cut " + std::to_string(cut));
      Rig r;
      From(r, number);
      sim::store_cut_after(cut);
      const Ending e = r.settings.write(number, Unsigned(kTo));
      whole = !sim::store_cut();
      sim::store_power_on();  // the flash answers again, and the program never stopped
      EXPECT_EQ(e.ok(), whole);
      if (!whole) {
        EXPECT_STREQ(e.text, kMaybe);
        late = late || InFlash(r, number) == kTo;
      }
      Check(r, number, e);
      ASSERT_LT(cut, 100u);
    }
    EXPECT_TRUE(late);  // the new value was there after "maybe"
  }
}

TEST(SettingsDoubt, AResetWithAnErrorAtEachCallSaysWhatIsKnown) {
  bool landed = false;
  bool came = true;
  for (std::uint32_t call = 0; came; ++call) {
    for (int mode = 0; mode < 8;
         ++mode) {  // 1 to 4 calls in a row fail, before or after their work
      const bool done = mode % 2 != 0;
      SCOPED_TRACE(std::string("call ") + std::to_string(call) + ", mode " +
                   std::to_string(mode));
      Rig r;
      From(r, kLimit);
      From(r, kSettingClaimHold);
      const std::uint32_t failures = r.store.failures();
      sim::store_fail_call(call, done, static_cast<std::uint32_t>(1 + mode / 2));
      const Ending e = r.settings.reset();
      came = sim::store_call_failed();
      sim::store_fail_call(UINT32_MAX, false);
      landed = landed || (e.ok() && r.store.failures() > failures);
      const bool record = sim::store_has(tpp::fw::kKeySettings);
      const bool hold = sim::store_has(tpp::fw::kKeyClaimHold);
      if (e.ok()) {
        EXPECT_TRUE(!record && !hold);
      }
      if (!e.ok() && std::strcmp(e.text, kFailed) == 0) {
        EXPECT_TRUE(record);
      }
      SettingValue v;
      EXPECT_TRUE(r.settings.read(kLimit, v).ok());
      EXPECT_EQ(v.number, record ? kFrom : 10);
      EXPECT_TRUE(r.settings.read(kSettingClaimHold, v).ok());
      EXPECT_EQ(v.number, hold ? kFrom : 5000);
      EXPECT_EQ(r.changes != 0, !record || !hold);
    }
    ASSERT_LT(call, 30u);
  }
  EXPECT_TRUE(landed);
}

TEST(SettingsDoubt, AResetOfTheHoldTimeAloneSaysWhatIsKnownToo) {
  bool came = true;
  for (std::uint32_t call = 0; came; ++call) {
    for (int mode = 0; mode < 8; ++mode) {
      SCOPED_TRACE(std::string("call ") + std::to_string(call) + ", mode " +
                   std::to_string(mode));
      Rig r;
      From(r, kSettingClaimHold);
      sim::store_fail_call(call, mode % 2 != 0, static_cast<std::uint32_t>(1 + mode / 2));
      const Ending e = r.settings.reset();
      came = sim::store_call_failed();
      sim::store_fail_call(UINT32_MAX, false);
      const bool hold = sim::store_has(tpp::fw::kKeyClaimHold);
      if (e.ok()) {
        EXPECT_FALSE(hold);
      }
      if (!e.ok() && std::strcmp(e.text, kMaybe) != 0) {
        EXPECT_TRUE(hold);
      }
      SettingValue v;
      EXPECT_TRUE(r.settings.read(kSettingClaimHold, v).ok());
      EXPECT_EQ(v.number, hold ? kFrom : 5000);
    }
    ASSERT_LT(call, 30u);
  }
}

TEST(SettingsDoubt, ValuesThatCouldNotBeReadAtTheStartAreToldWhenTheyCan) {
  Rig r;
  From(r, kLimit);
  tpp::fw::Claim claim(r.store, r.button);
  Settings later(r.store, kRows);
  int calls = 0;
  later.claim_by(claim);
  later.on_change(tpp::fw::Hook<std::int32_t>([&calls](std::int32_t) { ++calls; }));
  ASSERT_TRUE(claim.kept());
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(later.number(kLimit), 10);  // the program starts with the default
  sim::store_refuse(0);
  EXPECT_EQ(later.number(kLimit), 10);
  SettingValue v;
  EXPECT_TRUE(later.read(kLimit, v).ok());
  EXPECT_EQ(v.number, kFrom);
  EXPECT_EQ(calls, 1);
}

}  // namespace
