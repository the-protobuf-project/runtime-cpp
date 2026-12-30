// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/watchdog_test.cpp watchdog_test: the watchdog is armed for
 * one pass of the runner and stopped before the wait, a pass that stalls ends in a
 * restart with the reason WATCHDOG, and a chip whose watchdog cannot be stopped makes the
 * runner keep its waits short. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Runner;
using tpp::fw::RunnerOptions;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {
/// What an alarm sees of the watchdog while it runs.
struct Seen {
  bool armed = false;       ///< Armed during the pass.
  std::uint32_t ms = 0;     ///< With this time.
  std::uint32_t feeds = 0;  ///< Fed this many times when the alarm began.
  std::uint32_t after = 0;  ///< Fed this many times after the alarm fed twice.
};

TEST(Watchdog, ItIsArmedWhileThePassRunsAndStoppedBeforeTheWait) {
  sim::reset();
  RunnerOptions o;
  o.watchdog_ms = 3000;
  Runner runner(o);
  ASSERT_TRUE(runner.start(100).ok());
  Seen seen;
  ASSERT_TRUE(runner
                  .once(200,
                        [&seen](std::uint64_t) {
                          seen.armed = sim::watchdog_armed();
                          seen.ms = sim::watchdog_ms();
                        })
                  .ok());
  EXPECT_FALSE(sim::watchdog_armed());  // before the first pass
  runner.run_due(200);
  EXPECT_TRUE(seen.armed);
  EXPECT_EQ(seen.ms, 3000u);
  EXPECT_FALSE(sim::watchdog_armed());  // the pass is over: the runner may sleep as long
                                        // as it wants
}

TEST(Watchdog, TheRunnerFeedsItInsideAPassAndAHandlerCanFeedToo) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  Seen seen;
  Runner* r = &runner;
  ASSERT_TRUE(runner
                  .once(200,
                        [r, &seen](std::uint64_t) {
                          seen.feeds = sim::watchdog_feeds();
                          r->feed();
                          r->feed();
                          seen.after = sim::watchdog_feeds();
                        })
                  .ok());
  runner.run_due(200);
  EXPECT_GE(seen.feeds, 1u);  // the runner fed before the alarms
  EXPECT_EQ(seen.after, seen.feeds + 2);
}

TEST(Watchdog, APassThatStallsEndsInARestartWithTheReasonWatchdogAndCountsAsACrash) {
  sim::reset();
  {
    Runner runner;
    ASSERT_TRUE(runner.start(100).ok());
    ASSERT_TRUE(runner.once(200, [](std::uint64_t) { (void)sim::watchdog_expire(); })
                    .ok());  // the alarm hangs: the time passes with no feed
    runner.run_due(200);
    EXPECT_EQ(sim::restart_requests(), 1u);
  }
  sim::warm_restart();
  Runner again;
  ASSERT_TRUE(again.start(10).ok());
  EXPECT_EQ(again.boot_info().reason, TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(again.boot_info().crashes, 1u);
}

TEST(Watchdog, ADeviceThatSleepsWaitsForeverWithoutAWatchdogRestart) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.RunFor(100);
  EXPECT_FALSE(sim::watchdog_armed());
  EXPECT_FALSE(sim::watchdog_expire());  // nothing is armed between passes
  EXPECT_EQ(sim::restart_requests(), 0u);
}

TEST(Watchdog, WhenItCannotBeStoppedTheWaitsAreCutToHalfTheWatchdogTime) {
  sim::reset();
  sim::watchdog_can_stop(false);
  RunnerOptions o;
  o.watchdog_ms = 4000;
  Runner runner(o);
  ASSERT_TRUE(runner.start(100).ok());
  EXPECT_EQ(runner.run_due(1000),
            3000u);  // nothing is due, but the runner comes back before the watchdog
  EXPECT_TRUE(sim::watchdog_armed());
  EXPECT_EQ(runner.run_due(3000), 5000u);
}

TEST(Watchdog, ANormalChipLetsTheRunnerWaitUntilSomethingIsDue) {
  sim::reset();
  RunnerOptions o;
  o.watchdog_ms = 4000;
  Runner runner(o);
  ASSERT_TRUE(runner.start(100).ok());
  ASSERT_TRUE(runner.once(50000, [](std::uint64_t) {}).ok());
  EXPECT_EQ(runner.run_due(1000),
            50000u);  // far beyond the watchdog time: it is stopped, so this is safe
}

TEST(Watchdog, ARunnerThatWasNotBootedArmsNothing) {
  sim::reset();
  Runner runner;
  runner.run_due(10);
  EXPECT_FALSE(sim::watchdog_armed());
  EXPECT_EQ(sim::watchdog_feeds(), 0u);
}

}  // namespace
