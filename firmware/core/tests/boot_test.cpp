// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/boot_test.cpp boot_test.cpp: Boot is the first act: every
 * output at its safe level before any part or the application runs; then Check starts the
 * parts. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Active;
using tpp::fw::Life;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::Wire;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {

TEST(Boot, EveryOutputIsSetUpAtItsSafeLevelBeforeAnythingElse) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.wire.status().ok());
  ASSERT_TRUE(r.app.wire(r.runner).ok());
  ASSERT_EQ(sim::action_count(), 0u);  // wiring touches no pin
  r.device = tpp::link::memory::Connect(r.store, r.wire.a(), fv::LinkConfig()).value();
  ASSERT_TRUE(r.app.bind(r.device, r.runner).ok());
  ASSERT_EQ(sim::action_count(), 0u);  // binding touches no pin
  ASSERT_TRUE(r.runner.boot(r.now).ok());
  EXPECT_EQ(r.runner.life(), Life::Check);
  ASSERT_EQ(sim::action_count(),
            2u);  // the two outputs, and nothing else yet: no part has started
  for (std::size_t i = 0; i < 2; ++i) {
    const sim::Action a = sim::action_at(i);
    EXPECT_EQ(a.kind, sim::Kind::Setup);
    EXPECT_EQ(a.mode, TPP_HW_PIN_OUTPUT);
    EXPECT_EQ(a.level, 0);
  }
  EXPECT_EQ(sim::action_at(0).pin, fv::kLedPin);
  EXPECT_EQ(sim::action_at(1).pin, fv::kRelayPin);
  EXPECT_EQ(sim::mode(fv::kButtonPin),
            sim::kUnset);  // the parts start in Check, which has not run
  EXPECT_EQ(r.app.started_runs, 0);
}

TEST(Boot, TheOutputsAreSafeAlthoughTheLinkNeverOpens) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.StartWithoutLink());  // no Connection was made or bound: the order is
                                      // wire, boot, start
  ASSERT_GE(sim::action_count(), 2u);
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(0).pin, fv::kLedPin);
  EXPECT_EQ(sim::action_at(1).pin, fv::kRelayPin);
  r.RunFor(10000);  // the link never comes: the device waits for it and touches no output
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
  EXPECT_EQ(sim::mode(fv::kLedPin), TPP_HW_PIN_OUTPUT);
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
}

TEST(Boot, ASafeLevelOfOneIsWrittenAsOne) {
  sim::reset();
  static constexpr Wire kTable[] = {{"lamp", 4, Role::Output, Active::High, 1, false},
                                    {"valve", 5, Role::Output, Active::High, 0, true},
                                    {"button", 6, Role::Input, Active::High, 0, false}};
  Runner runner;
  ASSERT_TRUE(runner.wire(kTable).ok());
  ASSERT_TRUE(runner.boot(10).ok());
  EXPECT_EQ(sim::level(4), 1);
  EXPECT_EQ(sim::level(5), 0);
  EXPECT_EQ(sim::mode(6), sim::kUnset);  // an input is not touched by Boot
  EXPECT_EQ(sim::action_count(), 2u);
}

TEST(Boot, CheckStartsThePartsAndLinkWaitRunsStartedOnce) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  EXPECT_TRUE(r.started.ok());
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
  EXPECT_EQ(sim::mode(fv::kButtonPin), TPP_HW_PIN_INPUT_PULL_UP);
  EXPECT_EQ(r.app.started_runs, 1);
  r.RunFor(100);
  EXPECT_EQ(r.app.started_runs, 1);
  // the first four actions: the two safe setups of Boot, then the parts' own setups
  ASSERT_GE(sim::action_count(), 4u);
  EXPECT_EQ(sim::action_at(0).pin, fv::kLedPin);
  EXPECT_EQ(sim::action_at(1).pin, fv::kRelayPin);
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
}

TEST(Boot, BootRunsOnceAndStartAfterBootDoesNotBootAgain) {
  sim::reset();
  Runner runner;
  EXPECT_TRUE(runner.boot(1).ok());
  EXPECT_EQ(runner.boot(2), tpp::link::Status::BadState);
  EXPECT_TRUE(runner.start(3).ok());
  EXPECT_EQ(runner.life(), Life::LinkWait);
  EXPECT_EQ(runner.start(4), tpp::link::Status::BadState);  // not in Check any more
  EXPECT_EQ(runner.machine().moves(), 2u);
}

TEST(Boot, ABootThatIsNotRunByTheBoardStillRunsFirstInStart) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start(false));
  EXPECT_EQ(sim::action_at(0).pin, fv::kLedPin);
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
}

TEST(Boot, TheResetReasonAndTheCountAreRead) {
  sim::reset();
  Runner first;
  ASSERT_TRUE(first.boot(1).ok());
  EXPECT_EQ(first.boot_info().reason, TPP_HW_RESET_POWER_ON);
  EXPECT_EQ(first.boot_info().crashes, 0u);
  EXPECT_TRUE(first.boot_info().fresh);
  sim::set_reset_reason(TPP_HW_RESET_WATCHDOG);
  Runner second;
  ASSERT_TRUE(second.boot(2).ok());
  EXPECT_EQ(second.boot_info().reason, TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(second.boot_info().crashes, 1u);
  EXPECT_FALSE(second.boot_info().fresh);
  EXPECT_EQ(second.boot_info().boots, 2u);
}

TEST(Boot, APinTheChipRefusesIsReportedAndTheOthersAreStillSafe) {
  sim::reset();
  static constexpr Wire kTable[] = {{"ghost", 64, Role::Output, Active::High, 0, false},
                                    {"led", 3, Role::Output, Active::High, 1, false}};
  Runner runner;
  ASSERT_TRUE(runner.wire(kTable).ok());
  EXPECT_FALSE(runner.boot(1).ok());  // the first failure is returned
  EXPECT_EQ(runner.life(),
            Life::Check);  // and the device goes on: it must stay reachable to say so
  EXPECT_EQ(sim::level(3), 1);
}

TEST(Boot, AWiringTableThatIsWrongIsRefused) {
  Runner runner;
  static constexpr Wire kTwice[] = {{"a", 4, Role::Output, Active::High, 0, false},
                                    {"b", 4, Role::Output, Active::High, 0, false}};
  EXPECT_EQ(runner.wire(kTwice), tpp::link::Status::InvalidArgument);
  static constexpr Wire kBadSafe[] = {{"a", 4, Role::Output, Active::High, 3, false}};
  EXPECT_EQ(runner.wire(kBadSafe), tpp::link::Status::InvalidArgument);
}

TEST(Boot, ADeviceWithNoWiringBootsAndStarts) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(1).ok());
  EXPECT_EQ(runner.life(), Life::LinkWait);
  EXPECT_EQ(sim::action_count(), 0u);
}

}  // namespace
