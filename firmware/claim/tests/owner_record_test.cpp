// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/claim/tests/owner_record_test.cpp owner_record_test.cpp: an owner record that cannot be read at the start, and one of a newer firmware: the device waits safe, looks again by itself, and nobody can take it. @ingroup fw_claim */
#include "claim_rig.hpp"

using tpp::fw::kKeyClaimHold;
using tpp::fw::kKeyOwner;
using tpp::fw::kKeySettings;
using tpp::fw::Life;
using tpp::link::Rpc;
using tpp_fw_test::Up;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// Presses (the button is to ground) or releases the button.
void Press(bool down) {
  ASSERT_TRUE(sim::set_input(fv::kButtonPin, down ? 0 : 1));
}
/// A flash with an owner, settings and a hold time of 2 s; the device is off.
void Owned() {
  sim::reset();
  Press(false);
  auto r = Up();
  EXPECT_EQ(r->Claim(), 0);
  EXPECT_TRUE(r->store.save_u32(kKeySettings, 7).ok() && r->claim.set_hold_ms(2000).ok());
  r.reset();
  sim::power_loss();
  Press(false);
}
/// The same, and the owner record is one of format 2 with a good check value.
void Foreign() {
  Owned();
  std::byte raw[8]{std::byte{2}, std::byte{0x55}, std::byte{0x66}, std::byte{0x77}};
  const std::uint32_t crc = tpp::fw::Crc32({raw, 4});
  for (int i = 0; i < 4; ++i) {
    raw[4 + i] = static_cast<std::byte>((crc >> (8 * i)) & 0xFFu);
  }
  ASSERT_EQ(tpp_hw_store_put(kKeyOwner, raw, sizeof raw), TPP_LINK_OK);
}
/// True when everything of the owner is in the flash.
bool Whole() {
  return sim::store_has(kKeyOwner) && sim::store_has(kKeySettings) && sim::store_has(kKeyClaimHold);
}
/// True when nothing of an owner is there.
bool Empty() {
  return !sim::store_has(kKeyOwner) && !sim::store_has(kKeySettings) && !sim::store_has(kKeyClaimHold);
}

TEST(OwnerUnread, IsReadAgainAfterFiveSecondsAndTheDeviceGoesOnAsOwned) {
  for (std::uint32_t times = 1; times <= 3; ++times) {
    Owned();
    sim::store_fail_call(0, false, times);
    auto r = Up();
    EXPECT_EQ(r->runner.life(), Life::Unclaimed);
    EXPECT_EQ(sim::level(fv::kRelayPin), 0);
    EXPECT_EQ(r->Switch(true), Rpc::FailedPrecondition);
    r->For(4500);
    EXPECT_EQ(r->runner.life(), Life::Unclaimed);
    r->For(times == 1 ? 1000 : times == 2 ? 11'000 : 31'000);  // 5 s, 10 s and 20 s of waiting
    EXPECT_EQ(r->runner.life(), Life::Running) << times;
    EXPECT_EQ(r->store.failures(), 1u);  // looking again is not logged
    EXPECT_EQ(r->Switch(true), Rpc::Ok);
    EXPECT_EQ(r->claim.hold_ms(), 2000u);
    EXPECT_EQ(r->Claim(), 6);
    EXPECT_TRUE(Whole());
  }
}

TEST(OwnerUnread, IsLookedForEverMoreRarelyAndStillFound) {
  Owned();
  tpp::fw::Store store;
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};
  tpp::fw::Claim claim(store, button);
  EXPECT_EQ(claim.look(0), UINT64_MAX);  // nobody asked yet
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_FALSE(claim.claimed());
  std::uint64_t now = 100;
  std::uint64_t next = claim.look(now);
  EXPECT_EQ(next, now + 5000);
  int looks = 0;
  for (std::uint64_t wait = 10'000; now < 86'400'000; wait = wait < 300'000 ? 2 * wait : 600'000) {  // a day
    now = next;
    next = claim.look(now);
    EXPECT_EQ(next, now + wait);
    ++looks;
  }
  EXPECT_LE(looks, 152);
  EXPECT_EQ(store.failures(), 1u);
  sim::store_refuse(0);
  EXPECT_EQ(claim.look(now + 1), next);  // not before its time
  EXPECT_FALSE(claim.claimed());
  EXPECT_EQ(claim.look(next), UINT64_MAX);
  EXPECT_TRUE(claim.kept());
}

TEST(OwnerUnread, AFailureAtEachCallOfTheStartAndOfTheLooksLosesNothing) {
  for (std::uint32_t call = 0; call < 6; ++call) {
    for (std::uint32_t times = 1; times <= 5; ++times) {
      Owned();
      sim::store_fail_call(call, false, times);
      auto r = Up();
      r->For(160'000);  // 5, 10, 20, 40 and 80 s
      EXPECT_EQ(r->runner.life(), Life::Running) << call << times;
      EXPECT_TRUE(Whole() && r->claim.kept()) << call << times;
    }
  }
}

TEST(OwnerUnread, TheButtonDoesNothingUntilItIsKnown) {
  Owned();
  sim::store_refuse(TPP_LINK_E_IO);
  auto r = Up();
  Press(true);
  r->For(4000);
  sim::store_refuse(0);
  r->For(10'000);  // still held when the owner is found: that is no hold
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_EQ(sim::restart_requests(), 0u);
  EXPECT_TRUE(Whole());
  Press(false);
  r->For(100);
  Press(true);
  r->For(2200);  // the owner's hold time
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_TRUE(Empty());
}

TEST(OwnerUnread, AClaimLooksFirstAndNoOwnerIsStillNoOwner) {
  Owned();
  sim::store_fail_call(0, false);
  auto r = Up();
  EXPECT_EQ(r->Claim(), 6);
  r->For(5);
  EXPECT_EQ(r->runner.life(), Life::Running);
  r.reset();
  sim::reset();  // a new chip
  Press(false);
  sim::store_fail_call(0, false);
  r = Up();
  r->For(60'000);
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(r->Claim(), 0);
}

TEST(OwnerNewer, IsAnOwnerTheClaimIsRefusedAndNothingIsErased) {
  Foreign();
  const std::uint32_t steps = sim::store_steps();
  auto r = Up();
  for (int i = 0; i < 3; ++i) {
    EXPECT_EQ(r->Claim(), 9);
    EXPECT_EQ(r->Text(), "owner of newer firmware");
    EXPECT_EQ(r->Switch(true), Rpc::FailedPrecondition);
  }
  r->For(20'000);
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(sim::store_steps(), steps);
  EXPECT_TRUE(Whole());
  EXPECT_EQ(r->store.failures(), 0u);
}

TEST(OwnerNewer, TheHeldButtonGivesTheDeviceUpAndTheApplicationHearsNothing) {
  Foreign();
  tpp_fw_test::ClaimRig r;
  int seen = 0;
  ASSERT_TRUE(r.runner.watch(r.app.parts.button, [&seen](bool) { ++seen; }).ok());
  ASSERT_TRUE(r.Start() && r.Open());
  Press(true);
  r.For(1900);
  Press(false);  // too short
  r.For(3000);
  EXPECT_EQ(sim::restart_requests(), 0u);
  EXPECT_TRUE(Whole());
  Press(true);
  r.For(2100);
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_TRUE(Empty());
  EXPECT_EQ(seen, 0);
}

TEST(OwnerNewer, AFactoryResetThatIsCutOrFailsNeverLeavesSettingsWithNoOwner) {
  for (int mode = 0; mode < 3; ++mode) {  // the power goes; a call fails; a call fails after its work
    bool came = true;
    for (std::uint32_t at = 0; came; ++at) {
      Foreign();
      auto r = Up();
      if (mode == 0) {
        sim::store_cut_after(at);
      }
      Press(true);
      r->For(1000);  // the hold time is read
      if (mode != 0) {
        sim::store_fail_call(at, mode == 2);
      }
      r->For(1500);
      Press(false);
      came = mode == 0 ? sim::store_cut() : sim::store_call_failed();
      r.reset();
      sim::power_loss();
      sim::store_fail_call(UINT32_MAX, false);
      Press(false);
      EXPECT_TRUE(sim::store_has(kKeyOwner) || Empty()) << mode << at;
      if (!came) {
        EXPECT_TRUE(Empty()) << mode << at;
      }
      r = Up();
      EXPECT_EQ(r->Claim(), sim::store_has(kKeyOwner) && !Empty() && r->claim.locked() ? 9 : 0) << mode << at;
      ASSERT_LT(at, 50u);
    }
  }
}
}  // namespace
