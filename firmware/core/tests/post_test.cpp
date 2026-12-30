// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/post_test.cpp post_test.cpp: records posted from another
 * thread and from an "interrupt" reach the application on the runner's task; the runner
 * sleeps when idle and a post wakes it. The tests of the sleep of an idle runner and what
 * wakes it are in post_sleep_test.cpp. @ingroup fw_core */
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

TEST(Post, RecordsComeOutInOrderAndAFullQueueDropsAndCounts) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  std::uint32_t seen[32];
  std::uint32_t n = 0;
  runner.on_record([&seen, &n](const Record& r) { seen[n++] = r.value; });
  std::uint32_t accepted = 0;
  for (std::uint32_t i = 0; i < 20; ++i) {
    accepted += runner.post({1, i}).ok() ? 1u : 0u;
  }
  EXPECT_EQ(accepted, Runner::kPostSlots);
  EXPECT_EQ(runner.dropped_posts(), 20u - Runner::kPostSlots);
  EXPECT_EQ(runner.post({1, 99}), Status::WouldBlock);
  EXPECT_EQ(runner.run_due(200),
            UINT64_MAX);  // one round took them all, and nothing else is due
  ASSERT_EQ(n, Runner::kPostSlots);
  for (std::uint32_t i = 0; i < n; ++i) {
    EXPECT_EQ(seen[i], i);
  }
  EXPECT_TRUE(runner.post({1, 5}).ok());  // room again
}

TEST(Post, ARecordFromAnInterruptIsTakenLikeAnyOther) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  std::uint32_t what = 0, value = 0;
  runner.on_record([&what, &value](const Record& r) {
    what = r.what;
    value = r.value;
  });
  ASSERT_TRUE(runner.post_from_isr({7, 42}).ok());
  runner.run_due(150);
  EXPECT_EQ(what, 7u);
  EXPECT_EQ(value, 42u);
}

TEST(Post, TheApplicationsWhatKeepsTheTopBitFreeAndALibraryRecordIsNotGivenToIt) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  int calls = 0;
  runner.on_record([&calls](const Record&) { ++calls; });
  ASSERT_TRUE(runner.post({tpp::fw::kLibraryRecord | 3u, 0})
                  .ok());  // a watch that does not exist: ignored
  runner.run_due(150);
  EXPECT_EQ(calls, 0);
}

TEST(Post, ManyRecordsFromAnotherThreadAllArriveOnTheRunnersTask) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  Got got;
  runner.on_record([&got](const Record& r) {
    if (r.value < got.last) {
      got.out_of_order.fetch_add(1);
    }
    got.last = r.value;
    got.sum.fetch_add(r.value);
    got.count.fetch_add(1);
  });
  std::thread loop([&runner] { runner.run(); });
  constexpr std::uint32_t kN = 2000;
  std::uint32_t refused = 0;
  std::thread poster([&runner, &refused] {
    for (std::uint32_t i = 1; i <= kN; ++i) {
      while (!runner.post({1, i})
                  .ok()) {  // the queue is small: wait for room, as a task would
        ++refused;
        std::this_thread::yield();
      }
    }
  });
  poster.join();
  EXPECT_TRUE(Eventually([&got] { return got.count.load() == kN; }));
  runner.stop();
  loop.join();
  EXPECT_EQ(got.count.load(), kN);
  EXPECT_EQ(got.sum.load(), std::uint64_t{kN} * (kN + 1) / 2);
  EXPECT_EQ(got.out_of_order.load(), 0u);
  EXPECT_EQ(runner.dropped_posts(),
            refused);  // every refusal was counted, none was lost silently
}

TEST(Post, SeveralThreadsPostAtOnceAndNothingIsLostOrDoubled) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  Got got;
  runner.on_record([&got](const Record& r) {
    got.sum.fetch_add(r.value);
    got.count.fetch_add(1);
  });
  std::thread loop([&runner] { runner.run(); });
  constexpr std::uint32_t kPer = 500;
  std::thread posters[3];
  for (std::uint32_t t = 0; t < 3; ++t) {
    posters[t] = std::thread([&runner] {
      for (std::uint32_t i = 1; i <= kPer; ++i) {
        while (!runner.post({1, i}).ok()) {
          std::this_thread::yield();
        }
      }
    });
  }
  for (std::thread& p : posters) {
    p.join();
  }
  EXPECT_TRUE(Eventually([&got] { return got.count.load() == 3 * kPer; }));
  runner.stop();
  loop.join();
  EXPECT_EQ(got.count.load(), 3 * kPer);
  EXPECT_EQ(got.sum.load(), 3ull * kPer * (kPer + 1) / 2);
}

}  // namespace
