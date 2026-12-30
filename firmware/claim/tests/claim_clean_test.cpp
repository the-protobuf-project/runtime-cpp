// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/claim/tests/claim_clean_test.cpp claim_clean_test.cpp: a claim starts clean: no device without a kept owner uses settings, and no new owner gets the settings of an earlier one, whatever fails. @ingroup fw_claim */
#include <optional>
#include <string>

#include "settings_rig.hpp"
#include "tpp/firmware/claim/claim_serve.hpp"

using namespace settings_test;
using tpp::fw::ClaimResult;
using tpp::fw::kKeyClaimHold;
using tpp::fw::kKeyOwner;
using tpp::fw::kKeySettings;

namespace {
/// A program that starts on the flash as it is.
struct Device {
  /// Joins the parts, as the generated base does.
  Device() {
    settings.claim_by(claim);
  }
  tpp::fw::Store store;                                                                                   ///< The store.
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};  ///< The button.
  tpp::fw::Claim claim{store, button};                                                                    ///< The claim.
  Settings settings{store, kRows};                                                                        ///< The settings.
  /// True when a program here sees nothing of an earlier owner.
  bool clean() {
    return settings.value(kKey).size == 0 && settings.number(kLevel) == -5 && settings.number(kSettingClaimHold) == 5000 && claim.hold_ms() == 5000;
  }
};
/// How the owner got lost.
enum class Lost : std::uint8_t {
  Damaged,
  NeverWritten
};
constexpr Lost kLosses[] = {Lost::Damaged, Lost::NeverWritten};

/// A flash with the secrets of an owner and no good owner flag.
void Orphan(Lost how) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kKey, Bytes("hunter2")).ok());
  ASSERT_TRUE(r.settings.write(kLevel, Signed(3)).ok());
  ASSERT_TRUE(r.settings.write(kSettingClaimHold, Unsigned(2000)).ok());
  if (how == Lost::Damaged) {
    ASSERT_TRUE(sim::store_damage(kKeyOwner, 2));
  } else {
    ASSERT_TRUE(r.store.erase(kKeyOwner).ok());
  }
  sim::power_loss();
}
/// True when nothing of an earlier owner is in the flash.
bool FlashClean() {
  return !sim::store_has(kKeySettings) && !sim::store_has(kKeyClaimHold);
}
/// What must hold on a device after a claim that ended with got, with the store working: a kept owner has a clean flash, any other device uses nothing and keeps nothing.
void Holds(Device& d, ClaimResult got) {
  EXPECT_TRUE(d.clean());
  EXPECT_NE(got, ClaimResult::Already);
  EXPECT_EQ(d.claim.claimed(), got != ClaimResult::NotClean);
  EXPECT_EQ(d.claim.kept(), got == ClaimResult::Claimed);
  if (got == ClaimResult::Claimed) {
    EXPECT_TRUE(FlashClean() && sim::store_has(kKeyOwner));
  }
  EXPECT_EQ(d.settings.write(kName, Bytes("mine")).ok(), got == ClaimResult::Claimed);
  EXPECT_EQ(d.settings.value(kKey).size, 0);
}
/// The next start, and a claim if it has no owner: the owner then has a clean device.
void Next(bool owned) {
  sim::warm_restart();
  Device d;
  EXPECT_TRUE(d.clean());
  if (owned) {
    EXPECT_TRUE(d.claim.claimed());
  }
  if (!d.claim.claimed()) {
    EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  }
  EXPECT_TRUE(d.clean());
  EXPECT_TRUE(d.settings.write(kKey, Bytes("mine")).ok());
}

TEST(ClaimClean, ADeviceThatLostItsOwnerUsesNothingAndTheNextOwnerGetsNothing) {
  for (const Lost how : kLosses) {
    Orphan(how);
    ASSERT_TRUE(sim::store_has(kKeySettings));
    Device d;
    EXPECT_FALSE(d.claim.claimed());
    EXPECT_TRUE(d.clean());  // before the claim: the values are in the flash and nobody gets them
    EXPECT_STREQ(d.settings.write(kLevel, Signed(4)).text, "the claim is not kept");
    EXPECT_STREQ(d.settings.reset().text, "the claim is not kept");
    const ClaimResult got = d.claim.claim();
    EXPECT_EQ(got, ClaimResult::Claimed);
    Holds(d, got);
    Next(true);
  }
}

TEST(ClaimClean, AStoreThatFailedOnlyAtTheStartKeepsItsOwner) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kKey, Bytes("hunter2")).ok());
  sim::power_loss();
  Device d;
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_FALSE(d.claim.claimed());
  EXPECT_TRUE(d.clean());
  sim::store_refuse(0);
  EXPECT_TRUE(d.clean());
  EXPECT_EQ(d.claim.claim(), ClaimResult::Already);
  EXPECT_TRUE(d.claim.claimed() && d.claim.kept());
  EXPECT_EQ(d.settings.value(kKey).size, 7);  // it is the owner's device, with the owner's values
}

TEST(ClaimClean, UntilAClaimIsKeptNothingCanBeChangedAndAnotherClaimTriesAgain) {
  sim::reset();
  Device d;
  int calls = 0;
  d.settings.on_change(tpp::fw::Hook<std::int32_t>([&calls](std::int32_t) { ++calls; }));
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(d.claim.claim(), ClaimResult::NotKept);
  sim::store_refuse(0);
  EXPECT_TRUE(d.claim.claimed());
  for (const Ending& e : {d.settings.write(kKey, Bytes("hunter2")), d.settings.write(kSettingClaimHold, Unsigned(2000)), d.settings.reset()}) {
    EXPECT_EQ(e.code, code::kFailedPrecondition);
    EXPECT_STREQ(e.text, "the claim is not kept");
  }
  EXPECT_TRUE(FlashClean());
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  EXPECT_TRUE(d.settings.write(kKey, Bytes("hunter2")).ok());
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(d.claim.claim(), ClaimResult::Already);
  EXPECT_EQ(d.settings.value(kKey).size, 7);
}

TEST(ClaimClean, OldSettingsThatCannotBeErasedRefuseTheClaim) {
  Orphan(Lost::NeverWritten);
  Device d;
  ASSERT_FALSE(d.claim.claimed());
  sim::store_fail_call(1, false);  // the flag is read, the erase fails
  const tpp::fw::ClaimAnswer a = tpp::fw::AnswerClaim(d.claim);
  EXPECT_EQ(a.status, 13u);
  EXPECT_STREQ(a.text, "old settings not erased");
  EXPECT_FALSE(d.claim.claimed() || sim::store_has(kKeyOwner));
  EXPECT_TRUE(d.clean());
  Next(false);
}

TEST(ClaimClean, APowerCutAtEachStepOfTheClaim) {
  for (const Lost how : kLosses) {
    bool whole = false;
    for (std::uint32_t cut = 0; !whole; ++cut) {
      SCOPED_TRACE(cut);
      Orphan(how);
      std::optional<Device> d(std::in_place);
      sim::store_cut_after(cut);
      const ClaimResult got = d->claim.claim();
      whole = !sim::store_cut();
      EXPECT_EQ(got == ClaimResult::Claimed, whole);
      EXPECT_TRUE(d->clean());
      sim::store_power_on();  // the store comes back in the same run
      Holds(*d, got);
      d.reset();
      Next(whole);
      ASSERT_LT(cut, 100u);
    }
  }
}

TEST(ClaimClean, AFailureAtEachCallOfTheClaim) {
  for (const Lost how : kLosses) {
    bool came = true;
    for (std::uint32_t call = 0; came; ++call) {
      for (int mode = 0; mode < 8; ++mode) {  // 1 to 4 calls in a row fail, before or after their work
        const bool done = mode % 2 != 0;
        SCOPED_TRACE(std::string("call ") + std::to_string(call) + ", mode " + std::to_string(mode));
        Orphan(how);
        std::optional<Device> d(std::in_place);
        ASSERT_FALSE(d->claim.claimed());
        sim::store_fail_call(call, done, static_cast<std::uint32_t>(1 + mode / 2));
        const ClaimResult got = d->claim.claim();
        came = sim::store_call_failed();
        sim::store_fail_call(UINT32_MAX, false);
        Holds(*d, got);
        d.reset();
        Next(got == ClaimResult::Claimed);
      }
      ASSERT_LT(call, 30u);
    }
  }
}

}  // namespace
