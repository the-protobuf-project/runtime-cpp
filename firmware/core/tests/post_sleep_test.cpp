// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/post_sleep_test.cpp post_sleep_test.cpp: an idle runner
 * sleeps without spinning, and a post or an alarm wakes it at once; stop ends a sleeping
 * runner; a watched pin posts from the interrupt thread and the button is told on the
 * runner's task. @ingroup fw_core */
#include <atomic>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"
#include "post_rig.hpp"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Record;
using tpp::fw::Runner;
using tpp::link::Status;
namespace sim = tpp::fw::sim;

namespace {

TEST(Post, AnIdleRunnerSleepsWithoutSpinningAndAPostWakesItAtOnce) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  std::atomic<std::uint32_t> count{0};
  runner.on_record([&count](const Record&) { count.fetch_add(1); });
  std::thread loop([&runner] { runner.run(); });
  ASSERT_TRUE(Eventually([&runner] { return runner.rounds() >= 1; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const std::uint64_t asleep = runner.rounds();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_EQ(
      runner.rounds(),
      asleep);  // no rounds while there is nothing to do: it waits, it does not poll
  ASSERT_TRUE(runner.post({1, 1}).ok());
  EXPECT_TRUE(Eventually([&count] { return count.load() == 1; }));
  EXPECT_GT(runner.rounds(), asleep);
  runner.stop();
  loop.join();
}

TEST(Post, AnAlarmWakesTheSleepingRunnerAtItsTime) {
  sim::reset();
  Runner runner;
  const std::uint64_t t0 = tpp_os_now_ms();
  ASSERT_TRUE(runner.start(t0).ok());
  std::atomic<std::uint64_t> ran_at{0};
  ASSERT_TRUE(
      runner.once(t0 + 100, [&ran_at](std::uint64_t now) { ran_at.store(now); }).ok());
  std::thread loop([&runner] { runner.run(); });
  EXPECT_TRUE(Eventually([&ran_at] { return ran_at.load() != 0; }));
  runner.stop();
  loop.join();
  EXPECT_GE(ran_at.load(), t0 + 100);
  EXPECT_LT(ran_at.load(), t0 + 400);
}

TEST(Post, StopEndsARunnerThatIsAsleep) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  std::atomic<bool> done{false};
  std::thread loop([&] {
    runner.run();
    done.store(true);
  });
  ASSERT_TRUE(Eventually([&runner] { return runner.rounds() >= 1; }));
  runner.stop();
  EXPECT_TRUE(Eventually([&done] { return done.load(); }));
  loop.join();
}

TEST(Post, AWatchedPinPostsFromTheInterruptThreadAndTheButtonIsToldOnTheRunnersTask) {
  sim::reset();
  Runner runner;
  tpp::fw::Button button(
      tpp::fw::Wire{"b", 9, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false},
      tpp::fw::Button::Pull::Up, 20);
  ASSERT_TRUE(runner.add(button).ok());
  std::atomic<std::uint32_t> presses{0};
  std::atomic<std::thread::id> where{};
  ASSERT_TRUE(runner
                  .watch(button,
                         [&presses, &where](bool pressed) {
                           if (pressed) {
                             presses.fetch_add(1);
                           }
                           where.store(std::this_thread::get_id());
                         })
                  .ok());
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  std::thread loop([&runner] { runner.run(); });
  std::thread isr([] {
    sim::set_input(9, 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    sim::set_input(9, 1);
  });
  isr.join();
  EXPECT_TRUE(Eventually([&presses] { return presses.load() == 1; }));
  runner.stop();
  EXPECT_TRUE(where.load() == loop.get_id());
  loop.join();
}

}  // namespace
