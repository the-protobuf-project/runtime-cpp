// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/app/tests/claim_remembered_test.cpp claim_remembered_test.cpp: the remembered values and the claim: a factory reset and a new claim erase them all, those of fields that are gone too, whatever fails and
 * whenever the power goes; a value that waits is not written afterwards; and nothing is used or written while the device has no kept owner. @ingroup fw_app */
#include <optional>

#include "app_c_remembered_owner.h"
#include "settings_rig.hpp"
#include "tpp/firmware.hpp"
#include "tpp/firmware/app/app_c.hpp"

using namespace settings_test;
using tpp::fw::ClaimResult;
using tpp::fw::kFirstRememberedKey;
using tpp::fw::kKeyOwner;
using tpp::fw::kLastRememberedKey;

namespace {
constexpr std::uint32_t kGone = 1500;     ///< The key of a field that an older firmware had.
constexpr std::uint32_t kOutside = 2000;  ///< A key of the application itself.
constexpr std::byte kOne{1};              ///< Its value.

/// A program that starts on the flash as it is, joined as the generated base does it.
struct Device {
  std::uint64_t now = 1000;                                                                               ///< The clock.
  tpp::fw::Runner runner;                                                                                 ///< The runner.
  tpp::fw::Store store;                                                                                   ///< The store.
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};  ///< The button.
  tpp::fw::Claim claim{store, button};                                                                    ///< The claim.
  tpp::fw::Remembered<std::int32_t> speed{store, kFirstRememberedKey + 1, 7};                             ///< A number.
  tpp::fw::Remembered<char[9]> label{store, kFirstRememberedKey + 2, 8};                                  ///< A text.
  keeper c{tpp::fw::CHandle(speed), tpp::fw::CHandle(label)};                                             ///< The owner in C.
  /// Joins the parts and starts.
  Device() {
    claim.on_remembered(tpp::fw::Hook<bool>([this](bool counts) { speed.follow(counts), label.follow(counts); }));
    speed.load(runner, claim.kept());
    label.load(runner, claim.kept());
    (void)runner.start(now);
  }
  /// The time passes.
  void run(std::uint32_t ms) {
    for (const std::uint64_t end = now + ms; now < end;) {
      runner.run_due(++now);
    }
  }
  /// True when neither value is there, in C++ and in C.
  bool none() const {
    std::int32_t n = 0;
    char text[9];
    return !speed.get(n) && !label.get(text) && keeper_speed(&c) == -1 && !tpp_fw_remembered_get(&c.label, text, sizeof text);
  }
};
/// True when the flash has no remembered value.
bool FlashClean() {
  return tpp::fw::Store{}.look_range(kFirstRememberedKey, kLastRememberedKey) == tpp::fw::Found::Nothing;
}
/// The flash of an owned device: two values, one of a field that is gone, one of the application itself. With orphan the owner flag is lost.
void Owned(bool orphan) {
  sim::reset();
  Device d;
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  EXPECT_EQ(keeper_keep(&d.c, 3, "old"), 0);
  d.run(2100);
  EXPECT_FALSE(d.speed.waiting() || d.label.waiting());
  EXPECT_TRUE(d.store.save(kGone, {&kOne, 1}).ok() && d.store.save(kOutside, {&kOne, 1}).ok());
  if (orphan) {
    EXPECT_TRUE(d.store.erase(kKeyOwner).ok());
  }
  sim::power_loss();
}
/// The next start after a reset or a claim that was cut or failed: a device with no owner uses nothing, and its next owner gets nothing.
void Next() {
  sim::power_loss();
  Device d;
  if (!d.claim.claimed()) {
    EXPECT_TRUE(d.none());
    EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
    EXPECT_TRUE(d.none() && FlashClean());
  }
  EXPECT_TRUE(sim::store_has(kOutside));
  EXPECT_EQ(keeper_keep(&d.c, 4, "new"), 0);
  d.run(12000);
  EXPECT_FALSE(d.speed.waiting() || d.label.waiting());
  const Device again;
  EXPECT_EQ(keeper_speed(&again.c), 4);
}

TEST(ClaimRemembered, AFactoryResetErasesThemAllAndAValueThatWaitsIsNotWritten) {
  Owned(false);
  Device d;
  EXPECT_EQ(keeper_speed(&d.c), 3);
  EXPECT_EQ(keeper_keep(&d.c, 5, "late"), 0);
  EXPECT_TRUE(d.speed.waiting());
  ASSERT_TRUE(d.claim.give_up());
  EXPECT_TRUE(d.none() && FlashClean());
  EXPECT_FALSE(d.speed.waiting() || sim::store_has(kKeyOwner));
  EXPECT_EQ(keeper_keep(&d.c, 6, "stop"), 0);  // the application on its way to the restart
  d.run(30000);
  EXPECT_TRUE(FlashClean());
  Next();
}

TEST(ClaimRemembered, APowerCutAtEachStepOfTheResetNeverLeavesThemWithoutTheirOwner) {
  bool whole = false, owned = false;
  for (std::uint32_t cut = 0; !whole; ++cut) {
    SCOPED_TRACE(cut);
    Owned(false);
    std::optional<Device> d(std::in_place);
    sim::store_cut_after(cut);
    const bool given = d->claim.give_up();  // before the next line looks at the store: a compiler may evaluate the arguments of a call in any order
    EXPECT_EQ(given, !sim::store_cut());
    whole = !sim::store_cut();
    d.reset();
    sim::power_loss();
    owned = owned || (sim::store_has(kKeyOwner) && FlashClean());
    if (!sim::store_has(kKeyOwner)) {
      EXPECT_TRUE(FlashClean());
    }
    Next();
    ASSERT_LT(cut, 50u);
  }
  EXPECT_TRUE(owned);  // the state in between was seen: erased, and still owned
}

TEST(ClaimRemembered, AFailureAtEachCallOfTheResetLeavesTheDeviceClaimed) {
  bool came = true;
  for (std::uint32_t call = 0; came; ++call) {
    for (int mode = 0; mode < 6; ++mode) {  // 1 to 3 calls in a row fail, before or after their work
      SCOPED_TRACE(call * 10 + static_cast<std::uint32_t>(mode));
      Owned(false);
      std::optional<Device> d(std::in_place);
      sim::store_fail_call(call, mode % 2 != 0, static_cast<std::uint32_t>(1 + mode / 2));
      const bool gone = d->claim.give_up();
      came = sim::store_call_failed();
      sim::store_fail_call(UINT32_MAX, false);
      EXPECT_EQ(d->claim.claimed(), !gone);
      if (gone) {
        EXPECT_TRUE(FlashClean() && d->none() && !sim::store_has(kKeyOwner));
      }
      d.reset();
      Next();
    }
    ASSERT_LT(call, 50u);
  }
}

TEST(ClaimRemembered, AClaimStartsCleanAtEachCutAndEachFailure) {
  for (int mode = 0; mode < 7; ++mode) {  // the power goes; or 1 to 3 calls fail, before or after their work
    bool came = true;
    for (std::uint32_t at = 0; came; ++at) {
      SCOPED_TRACE(at * 10 + static_cast<std::uint32_t>(mode));
      Owned(true);
      std::optional<Device> d(std::in_place);
      EXPECT_TRUE(d->none());  // they are in the flash and nobody gets them
      if (mode == 0) {
        sim::store_cut_after(at);
      } else {
        sim::store_fail_call(at, mode % 2 == 0, static_cast<std::uint32_t>((mode + 1) / 2));
      }
      const ClaimResult got = d->claim.claim();
      came = mode == 0 ? sim::store_cut() : sim::store_call_failed();
      sim::store_power_on();
      sim::store_fail_call(UINT32_MAX, false);
      EXPECT_TRUE(d->none());
      if (got == ClaimResult::Claimed) {
        EXPECT_TRUE(FlashClean());
      }
      if (sim::store_has(kKeyOwner)) {
        EXPECT_TRUE(FlashClean());
      }
      EXPECT_EQ(d->claim.claimed(), got != ClaimResult::NotClean);
      d.reset();
      Next();
      ASSERT_LT(at, 50u);
    }
  }
}

TEST(ClaimRemembered, AValueThatCannotBeErasedRefusesTheClaim) {
  Owned(true);
  Device d;
  ASSERT_FALSE(d.claim.claimed());
  sim::store_fail_call(4, false);  // the flag is read, the settings and the hold time go, the first value is found, and its erase fails
  EXPECT_EQ(d.claim.claim(), ClaimResult::NotClean);
  EXPECT_FALSE(d.claim.claimed() || sim::store_has(kKeyOwner));
  EXPECT_TRUE(d.none());
}

TEST(ClaimRemembered, UntilTheClaimIsKeptAValueHoldsInMemoryOnly) {
  sim::reset();
  Device d;
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(d.claim.claim(), ClaimResult::NotKept);
  sim::store_refuse(0);
  EXPECT_EQ(keeper_keep(&d.c, 5, "a"), 0);
  d.run(30000);
  EXPECT_EQ(keeper_speed(&d.c), 5);
  EXPECT_TRUE(d.speed.waiting() && FlashClean());
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  EXPECT_TRUE(d.none());
}

TEST(ClaimRemembered, AnOwnerThatIsFoundLaterGetsTheValuesBack) {
  Owned(false);
  sim::store_refuse(TPP_LINK_E_IO);
  Device d;
  EXPECT_TRUE(d.none());
  sim::store_refuse(0);
  EXPECT_EQ(d.claim.claim(), ClaimResult::Already);
  EXPECT_EQ(keeper_speed(&d.c), 3);
}

}  // namespace
