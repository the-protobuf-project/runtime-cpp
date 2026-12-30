// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/tests/claim_test.cpp claim_test.cpp: the claim over a real
 * session: the first claim, the second one, a restart, a lost link, what is refused while
 * Unclaimed, and a device without the option. @ingroup fw_claim */
#include "claim_rig.hpp"
#include "crash_rig.hpp"

using tpp::fw::Life;
using tpp::link::Rpc;
using tpp_fw_test::Up;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {

TEST(Claim, ANewDeviceIsUnclaimedItsOutputsAreSafeAndItRefusesEveryOtherMethod) {
  sim::reset();
  auto r = Up();
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_EQ(r->app.started_runs, 0);
  EXPECT_EQ(r->app.up_runs, 0);
  EXPECT_FALSE(r->runner.serving());
  EXPECT_EQ(r->Switch(true), Rpc::FailedPrecondition);
  EXPECT_EQ(r->Ask({0x0A, 0x00}),
            Rpc::FailedPrecondition);  // describe, a command of the device service
  EXPECT_EQ(
      r->Ask({}),
      Rpc::FailedPrecondition);  // no member: one that a later host knows looks the same
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyOwner));
}

TEST(Claim, TheFirstClaimStartsTheApplicationAndTheSecondIsRefused) {
  sim::reset();
  auto r = Up();
  EXPECT_EQ(r->Claim(), 0);
  EXPECT_EQ(r->Text(), "");
  r->For(5);
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_EQ(r->app.started_runs, 1);
  EXPECT_EQ(r->app.up_runs, 1);
  const Life want[] = {Life::Check, Life::Unclaimed, Life::LinkWait, Life::Running};
  ASSERT_EQ(r->runner.machine().moves(), 4u);
  for (std::uint32_t i = 0; i < 4; ++i) {
    EXPECT_EQ(r->runner.machine().move_at(i).to, want[i]) << i;
  }
  EXPECT_EQ(r->Switch(true), Rpc::Ok);
  EXPECT_EQ(sim::level(fv::kLedPin), 1);
  EXPECT_EQ(r->Claim(), 6);  // ALREADY_EXISTS
  EXPECT_EQ(r->Text(), "already claimed");
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_EQ(r->app.started_runs, 1);
  EXPECT_EQ(r->Ask({0x0A, 0x00}),
            Rpc::Unimplemented);  // this device has no device service
}

TEST(Claim, SurvivesARestartACrashAndAPowerLoss) {
  sim::reset();
  auto r = Up();
  ASSERT_EQ(r->Claim(), 0);
  r.reset();
  for (int i = 0; i < 3; ++i) {
    if (i == 1) {
      sim::crash();
    }
    if (i == 2) {
      sim::power_loss();
    } else {
      sim::warm_restart();
    }
    r = Up();
    EXPECT_EQ(r->runner.life(), Life::Running) << i;
    EXPECT_EQ(r->app.started_runs, 1);
    EXPECT_EQ(r->Claim(), 6);
    r.reset();
  }
}

TEST(Claim, ALinkLostBeforeTheClaimArrivesLeavesTheDeviceUnclaimed) {
  sim::reset();
  auto r = Up();
  ASSERT_TRUE(r->SendClaim());
  r->call = tpp::link::Call{};
  r->host.Close();  // it never left the host
  r->For(20000);
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  ASSERT_TRUE(r->host.Reopen());
  ASSERT_TRUE(r->Open());
  EXPECT_EQ(r->Claim(), 0);
}

TEST(Claim, ALinkLostBeforeTheReplyKeepsTheClaimAndTheHostLearnsItOnTheNextTry) {
  sim::reset();
  auto r = Up();
  ASSERT_TRUE(r->SendClaim());
  for (int i = 0; i < 100 && !sim::store_has(tpp::fw::kKeyOwner); ++i, ++r->now) {
    r->host.pump(r->now);
    r->runner.run_due(r->now);
  }
  ASSERT_TRUE(sim::store_has(tpp::fw::kKeyOwner));
  EXPECT_FALSE(r->done);  // the reply did not reach the host
  r->call = tpp::link::Call{};
  r->host.Close();
  EXPECT_EQ(r->app.started_runs, 1);
  ASSERT_TRUE(r->Run([&r] { return r->runner.life() == Life::LinkLost; }));
  ASSERT_TRUE(r->host.Reopen());
  ASSERT_TRUE(r->Open());
  EXPECT_EQ(r->runner.life(), Life::Running);
  EXPECT_EQ(r->Claim(), 6);
}

TEST(Claim, BytesThatAreNoCommandAreRefusedAndDoNotClaim) {
  sim::reset();
  auto r = Up();
  EXPECT_EQ(r->Ask({0x92}), Rpc::InvalidArgument);
  EXPECT_EQ(r->Ask({0x92, 0x01}), Rpc::InvalidArgument);
  EXPECT_EQ(r->Ask({0x92, 0x01, 0x05}), Rpc::InvalidArgument);  // a length past the end
  EXPECT_EQ(r->Ask({0x90, 0x01, 0x01}),
            Rpc::InvalidArgument);  // a number where a message must be
  EXPECT_EQ(r->Ask({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01}), Rpc::InvalidArgument);
  EXPECT_EQ(r->Ask({0x92, 0x01, 0x00, 0x0A, 0x00}), Rpc::InvalidArgument);  // two members
  EXPECT_EQ(r->runner.life(), Life::Unclaimed);
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyOwner));
}

TEST(Claim, AnUnclaimedDeviceSleepsAndRunsNothingOfTheApplication) {
  sim::reset();
  auto r = Up();
  int runs = 0;
  ASSERT_TRUE(r->runner.once(r->now + 10, [&runs](std::uint64_t) { ++runs; }).ok());
  r->runner.on_record([&runs](const tpp::fw::Record&) { ++runs; });
  ASSERT_TRUE(r->runner.post({1, 2}).ok());
  r->For(500);
  EXPECT_EQ(runs, 0);
  EXPECT_GT(r->runner.run_due(r->now),
            r->now);  // the alarm that is due does not keep it awake
}

TEST(Claim, SafeWithNoOwnerAnswersOnlyTheClaimAndStaysSafe) {
  sim::reset();
  Up().reset();
  for (int i = 0; i < 3; ++i) {
    tpp_fw_test::Crash();
    if (i < 2) {
      Up().reset();
    }
  }
  auto r = Up();
  ASSERT_EQ(r->runner.life(), Life::Safe);
  EXPECT_EQ(r->Ask({0x0A, 0x00}), Rpc::FailedPrecondition);
  EXPECT_EQ(r->Switch(true), Rpc::FailedPrecondition);
  EXPECT_EQ(r->Claim(), 0);
  EXPECT_TRUE(sim::store_has(tpp::fw::kKeyOwner));
  r->For(100);
  EXPECT_EQ(r->runner.life(), Life::Safe);  // the claim is no way out of Safe
  EXPECT_EQ(r->app.started_runs, 0);
  EXPECT_EQ(r->Claim(), 6);
  EXPECT_EQ(r->Ask({0x0A, 0x00}), Rpc::Unimplemented);
  EXPECT_EQ(r->Switch(true), Rpc::Unimplemented);
}

TEST(Claim, ADeviceWithoutTheOptionIsAsInBuildOneAndNeverTouchesTheStore) {
  sim::reset();
  sim::store_refuse(TPP_LINK_E_IO);
  tpp_fw_test::Rig<> r;
  ASSERT_TRUE(r.Start());
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
  ASSERT_TRUE(r.RunOpen());
  EXPECT_EQ(r.runner.machine().moves(), 3u);
  EXPECT_FALSE(sim::watching(fv::kButtonPin));
  ASSERT_TRUE(r.host.dim(1, r.now).ok());  // id 32, which nobody serves here
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::Unimplemented);
  EXPECT_EQ(sim::store_steps(), 0u);
}

}  // namespace
