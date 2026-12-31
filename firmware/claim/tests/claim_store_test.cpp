// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/tests/claim_store_test.cpp claim_store_test.cpp: the claim and
 * its store: a power loss at every flash step, a damaged flag, a store that refuses, and
 * the held button that gives the claim up. @ingroup fw_claim */
#include "claim_rig.hpp"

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
/// A claimed device with the button up.
std::unique_ptr<tpp_fw_test::ClaimRig> Claimed() {
  sim::reset();
  Press(false);
  auto r = Up();
  EXPECT_EQ(r->Claim(), 0);
  r->For(5);
  EXPECT_EQ(r->runner.life(), Life::Running);
  return r;
}

TEST(ClaimStore, APowerLossAtEveryStepOfTheClaimLeavesItClaimedOrNot) {
  bool saw_claimed = false;
  bool saw_not = false;
  for (std::uint32_t cut = 0; cut < 6;
       ++cut) {  // a new device: nothing to erase, so these are the steps of the flag
    sim::reset();
    auto r = Up();
    sim::store_cut_after(cut);
    ASSERT_TRUE(r->SendClaim());
    r->For(100);
    const bool cut_in_claim = sim::store_cut();
    r.reset();
    sim::power_loss();
    r = Up();
    const bool claimed = r->runner.life() == Life::Running;
    EXPECT_TRUE(claimed || r->runner.life() == Life::Unclaimed) << cut;
    EXPECT_TRUE(claimed || cut_in_claim) << cut;  // a claim that ended is kept
    EXPECT_EQ(r->store.failures(), 0u) << cut;
    EXPECT_EQ(r->Claim(), claimed ? 6 : 0) << cut;
    r->For(5);
    EXPECT_EQ(r->runner.life(), Life::Running);
    (claimed ? saw_claimed : saw_not) = true;
  }
  EXPECT_TRUE(saw_claimed && saw_not);
}

TEST(ClaimStore, ADamagedFlagIsNoOwnerIsCountedAndCanBeClaimedAgain) {
  Claimed().reset();
  ASSERT_TRUE(sim::store_damage(tpp::fw::kKeyOwner, 2));
  sim::warm_restart();
  auto r = Up();
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(r->store.failures(), 1u);
  EXPECT_EQ(r->Claim(), 0);
  r.reset();
  sim::warm_restart();
  EXPECT_EQ(Up()->runner.life(), Life::Running);
}

TEST(ClaimStore, AStoreThatRefusesDoesNotStopTheDeviceAndTheReplySaysSo) {
  sim::reset();
  sim::store_refuse(TPP_LINK_E_IO);
  auto r = Up();
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(r->Claim(), 0);
  EXPECT_EQ(r->Text(), "not kept: store failed");
  r->For(5);
  EXPECT_EQ(r->Switch(true), Rpc::Ok);
  EXPECT_GE(r->store.failures(), 2u);
}

TEST(ClaimStore, HoldingTheButtonGivesTheClaimUpAndRestarts) {
  auto r = Claimed();
  EXPECT_EQ(r->Switch(true), Rpc::Ok);
  Press(true);
  r->For(4900);
  EXPECT_EQ(r->runner.life(), Life::Running);
  Press(false);  // too short
  r->For(6000);
  EXPECT_EQ(sim::restart_requests(), 0u);
  Press(true);
  r->For(5100);
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);  // safe before the restart
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyOwner));
  r.reset();
  sim::warm_restart();  // the button is still held
  r = Up();
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(r->Claim(), 0);
  r->For(10000);  // a button that was down before the claim is no hold
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_EQ(sim::restart_requests(), 1u);
}

TEST(ClaimStore, TheHoldTimeIsASettingAndABadOneIsTheDefault) {
  auto r = Claimed();
  EXPECT_EQ(r->claim.hold_ms(), 5000u);
  EXPECT_EQ(r->claim.set_hold_ms(999), tpp::link::Status::InvalidArgument);
  ASSERT_TRUE(r->claim.set_hold_ms(1500).ok());
  Press(true);
  r->For(1600);
  EXPECT_EQ(sim::restart_requests(), 1u);
  tpp::fw::Store s;
  ASSERT_TRUE(s.save_u32(tpp::fw::kKeyClaimHold, 1).ok());
  EXPECT_EQ(r->claim.hold_ms(), 5000u);
}

TEST(ClaimStore, AGiveUpThatTheStoreRefusesLeavesTheDeviceClaimed) {
  auto r = Claimed();
  sim::store_refuse(TPP_LINK_E_IO);
  Press(true);
  r->For(6000);
  EXPECT_EQ(sim::restart_requests(), 0u);
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_GE(r->store.failures(), 1u);
}

TEST(ClaimStore, TheApplicationCanWatchTheSameButton) {
  sim::reset();
  Press(false);
  tpp_fw_test::ClaimRig r;
  int seen = 0;
  ASSERT_TRUE(r.runner.watch(r.app.parts.button, [&seen](bool) { ++seen; }).ok());
  ASSERT_TRUE(r.Start() && r.Open());
  Press(true);
  r.For(100);
  Press(false);
  r.For(100);
  EXPECT_EQ(seen, 0);  // Unclaimed: the application does not hear it
  ASSERT_EQ(r.Claim(), 0);
  r.For(5);
  Press(true);
  r.For(5200);
  EXPECT_EQ(seen, 1);
  EXPECT_EQ(sim::restart_requests(), 1u);
}

TEST(ClaimStore, AFactoryResetKeepsTheGrant) {
  auto r = Claimed();
  const std::array<std::byte, 128> grant{
      std::byte{1}};  // its bytes: the store keeps them
  ASSERT_TRUE(r->store.save(tpp::fw::kKeyGrant, grant).ok());
  Press(true);
  r->For(6000);  // the held button: the factory reset
  ASSERT_EQ(sim::restart_requests(), 1u);
  EXPECT_FALSE(r->store.holds(tpp::fw::kKeyOwner));
  EXPECT_TRUE(r->store.holds(tpp::fw::kKeyGrant));  // a paid feature stays paid
}

}  // namespace
