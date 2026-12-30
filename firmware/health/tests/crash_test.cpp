// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/crash_test.cpp crash_test.cpp: the crash loop rule: three
 * crashes without a healthy time in between end in Safe; what counts as a crash; a
 * damaged retained block is a clean start; a healthy run clears the count.
 * @ingroup fw_health */
#include "crash_rig.hpp"

using tpp::fw::Life;
using tpp::fw::RunnerOptions;
using tpp_fw_test::Boot;
using tpp_fw_test::Crash;
using tpp_fw_test::Stored;
namespace sim = tpp::fw::sim;

namespace {

TEST(CrashLoop, TheFirstTwoCrashesStartNormallyAndTheThirdEndsInSafe) {
  sim::reset();
  EXPECT_EQ(Boot()->runner.life(), Life::LinkWait);  // the power-on start
  Crash();
  auto second = Boot();
  EXPECT_EQ(second->runner.life(), Life::LinkWait);
  EXPECT_EQ(second->runner.boot_info().crashes, 1u);
  second.reset();
  Crash();
  auto third = Boot();
  EXPECT_EQ(third->runner.life(), Life::LinkWait);
  EXPECT_EQ(third->runner.boot_info().crashes, 2u);
  third.reset();
  Crash();
  auto fourth = Boot();
  EXPECT_EQ(fourth->runner.life(), Life::Safe);
  EXPECT_EQ(fourth->runner.boot_info().crashes, 3u);
  EXPECT_TRUE(fourth->runner.boot_info().loop);
}

TEST(CrashLoop, WatchdogAndBrownoutCountLikeACrashAndASoftwareRestartDoesNot) {
  sim::reset();
  Boot().reset();
  for (const tpp_hw_reset why : {TPP_HW_RESET_WATCHDOG, TPP_HW_RESET_BROWNOUT}) {
    sim::warm_restart();
    sim::set_reset_reason(why);
    Boot().reset();
  }
  sim::warm_restart();
  sim::set_reset_reason(TPP_HW_RESET_SOFTWARE);
  auto kept = Boot();
  EXPECT_EQ(kept->runner.boot_info().crashes,
            2u);  // a software restart keeps the count and adds nothing
  EXPECT_EQ(kept->runner.life(), Life::LinkWait);
  kept.reset();
  sim::warm_restart();
  sim::set_reset_reason(TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(Boot()->runner.life(), Life::Safe);
}

TEST(CrashLoop, ADamagedRetainedBlockIsACleanStartThatTrustsNoOldCount) {
  sim::reset();
  Boot().reset();
  Crash();
  Boot().reset();
  Crash();
  Boot().reset();
  sim::retained()[10] ^=
      0xFF;  // the block is damaged before the crash that would have made three
  Crash();
  auto r = Boot();
  EXPECT_EQ(r->runner.life(), Life::LinkWait);
  EXPECT_TRUE(r->runner.boot_info().fresh);
  EXPECT_EQ(r->runner.boot_info().crashes, 1u);
}

TEST(CrashLoop, ABlockOfGarbageAfterPowerLossIsACleanStart) {
  sim::reset();
  Boot().reset();
  sim::power_loss();
  auto r = Boot();
  EXPECT_EQ(r->runner.life(), Life::LinkWait);
  EXPECT_TRUE(r->runner.boot_info().fresh);
  EXPECT_EQ(r->runner.boot_info().crashes, 0u);
}

TEST(CrashLoop, ARunThatIsHealthyForLongEnoughClearsTheCount) {
  sim::reset();
  RunnerOptions o;
  o.healthy_ms = 1000;
  Boot(o).reset();
  Crash();
  Boot(o).reset();
  Crash();
  auto r = Boot(o);
  ASSERT_EQ(r->runner.boot_info().crashes, 2u);
  r->RunFor(500);
  EXPECT_EQ(Stored().crashes, 2u);  // not yet
  r->RunFor(600);
  EXPECT_EQ(Stored().crashes, 0u);  // cleared in the block itself, while the device runs
  r.reset();
  Crash();
  auto after = Boot(o);
  EXPECT_EQ(after->runner.life(),
            Life::LinkWait);  // the count was cleared: this is the first crash again
  EXPECT_EQ(after->runner.boot_info().crashes, 1u);
}

TEST(CrashLoop, ARunThatCrashesBeforeItIsHealthyKeepsCounting) {
  sim::reset();
  RunnerOptions o;
  o.healthy_ms = 1000;
  Boot(o).reset();
  Crash();
  Boot(o)->RunFor(900);
  Crash();
  Boot(o)->RunFor(900);
  Crash();
  EXPECT_EQ(Boot(o)->runner.life(), Life::Safe);
}

}  // namespace
