// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/safe_mode_test.cpp safe_mode_test.cpp: the state Safe
 * after a crash loop: every output safe, the application and the parts not started, the
 * link still answers, and the way out. @ingroup fw_health */
#include "crash_rig.hpp"

using tpp::fw::Life;
using tpp::fw::RunnerOptions;
using tpp::link::Rpc;
using tpp_fw_test::Boot;
using tpp_fw_test::Crash;
using tpp_fw_test::EnterSafe;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {

TEST(SafeMode, EveryOutputIsSafeAndTheApplicationAndThePartsDoNotStart) {
  auto r = EnterSafe();
  ASSERT_EQ(r->runner.life(), Life::Safe);
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(r->app.started_runs, 0);
  EXPECT_EQ(sim::mode(fv::kButtonPin), sim::kUnset);  // the button part was not started
  EXPECT_FALSE(r->runner.serving());
  r->RunFor(500);
  EXPECT_EQ(r->app.up_runs, 0);
}

TEST(SafeMode, StillAnswersOverLinkAndRefusesTheCommandsOfTheApplication) {
  auto r = EnterSafe();
  ASSERT_EQ(r->runner.life(), Life::Safe);
  ASSERT_TRUE(r->RunUntil(
      [&r] { return r->host.opened; }));    // the session opens: the device answers
  EXPECT_EQ(r->runner.life(), Life::Safe);  // and stays in Safe
  ASSERT_TRUE(r->host.switch_lamp(true, r->now).ok());
  ASSERT_TRUE(r->RunAnswer());
  EXPECT_EQ(r->host.answer.status,
            Rpc::Unimplemented);  // the answer comes, the application is not asked
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  ASSERT_TRUE(r->host.get(r->now).ok());
  ASSERT_TRUE(r->RunAnswer());
  EXPECT_EQ(r->host.answer.status, Rpc::Unimplemented);
}

TEST(SafeMode, AlarmsAndPostedRecordsOfTheApplicationDoNotRun) {
  auto r = EnterSafe();
  ASSERT_EQ(r->runner.life(), Life::Safe);
  int alarms = 0;
  int records = 0;
  ASSERT_TRUE(r->runner.once(r->now + 10, [&alarms](std::uint64_t) { ++alarms; }).ok());
  r->runner.on_record([&records](const tpp::fw::Record&) { ++records; });
  ASSERT_TRUE(r->runner.post({1, 2}).ok());
  r->RunFor(100);
  EXPECT_EQ(alarms, 0);
  EXPECT_EQ(records, 0);
}

TEST(SafeMode, TriesOneRestartAfterTheRetryTimeAndEndsInSafeAgainIfItCrashes) {
  RunnerOptions o;
  o.safe_retry_ms = 5000;
  auto safe = EnterSafe(o);
  ASSERT_EQ(safe->runner.life(), Life::Safe);
  safe->RunFor(4900);
  EXPECT_EQ(sim::restart_requests(), 0u);
  safe->RunFor(200);
  EXPECT_EQ(sim::restart_requests(), 1u);  // it asked the chip to restart
  EXPECT_EQ(safe->runner.life(), Life::Boot);
  safe.reset();
  sim::warm_restart();  // the restart: reason SOFTWARE
  auto retry = Boot(o);
  EXPECT_EQ(retry->runner.life(), Life::LinkWait);  // one more try
  EXPECT_EQ(retry->runner.boot_info().crashes, 2u);
  retry.reset();
  Crash();
  EXPECT_EQ(Boot(o)->runner.life(), Life::Safe);  // it crashed again
}

TEST(SafeMode, ARestartFromSafeByTheApplicationAllowsOneTryToo) {
  auto safe = EnterSafe();
  ASSERT_EQ(safe->runner.life(), Life::Safe);
  ASSERT_TRUE(safe->runner.restart(safe->now).ok());
  EXPECT_EQ(sim::restart_requests(), 1u);
  safe.reset();
  sim::warm_restart();
  EXPECT_EQ(Boot()->runner.life(), Life::LinkWait);
}

TEST(SafeMode, APowerLossLeavesSafeForACleanStart) {
  auto safe = EnterSafe();
  ASSERT_EQ(safe->runner.life(), Life::Safe);
  safe.reset();
  sim::power_loss();
  auto after = Boot();
  EXPECT_EQ(after->runner.life(), Life::LinkWait);
  EXPECT_TRUE(after->runner.boot_info().fresh);
}

}  // namespace
