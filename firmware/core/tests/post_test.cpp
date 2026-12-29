/** @file firmware/core/tests/post_test.cpp post_test.cpp: records posted from another thread and from an "interrupt" reach the application on the runner's task; the runner sleeps when idle and a post wakes it. @ingroup fw_core */
#include <atomic>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::Record;
using tpp::fw::Runner;
using tpp::link::Status;
namespace sim = tpp::fw::sim;

namespace {
/// What the application saw of the records (on the runner's thread; read by the test thread).
struct Got {
  std::atomic<std::uint32_t> count{0};   ///< How many records.
  std::atomic<std::uint64_t> sum{0};     ///< The sum of the values.
  std::atomic<std::uint32_t> out_of_order{0};  ///< How many came before an earlier one.
  std::uint32_t last = 0;                ///< The last value of the only sender; the runner's thread only.
};
/// Waits up to a second for the condition.
template <class F>
bool Eventually(const F& f) {
  for (int i = 0; i < 1000 && !f(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  return f();
}
}  // namespace

TEST(Post, RecordsComeOutInOrderAndAFullQueueDropsAndCounts) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  std::uint32_t seen[32];
  std::uint32_t n = 0;
  runner.on_record([&seen, &n](const Record& r) { seen[n++] = r.value; });
  std::uint32_t accepted = 0;
  for (std::uint32_t i = 0; i < 20; ++i) accepted += runner.post({1, i}).ok() ? 1u : 0u;
  EXPECT_EQ(accepted, Runner::kPostSlots);
  EXPECT_EQ(runner.dropped_posts(), 20u - Runner::kPostSlots);
  EXPECT_EQ(runner.post({1, 99}), Status::WouldBlock);
  EXPECT_EQ(runner.run_due(200), UINT64_MAX);  // one round took them all, and nothing else is due
  ASSERT_EQ(n, Runner::kPostSlots);
  for (std::uint32_t i = 0; i < n; ++i) EXPECT_EQ(seen[i], i);
  EXPECT_TRUE(runner.post({1, 5}).ok());  // room again
}

TEST(Post, ARecordFromAnInterruptIsTakenLikeAnyOther) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(100).ok());
  std::uint32_t what = 0, value = 0;
  runner.on_record([&what, &value](const Record& r) { what = r.what; value = r.value; });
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
  ASSERT_TRUE(runner.post({tpp::fw::kLibraryRecord | 3u, 0}).ok());  // a watch that does not exist: ignored
  runner.run_due(150);
  EXPECT_EQ(calls, 0);
}

TEST(Post, ManyRecordsFromAnotherThreadAllArriveOnTheRunnersTask) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(tpp_os_now_ms()).ok());
  Got got;
  runner.on_record([&got](const Record& r) {
    if (r.value < got.last) got.out_of_order.fetch_add(1);
    got.last = r.value;
    got.sum.fetch_add(r.value);
    got.count.fetch_add(1);
  });
  std::thread loop([&runner] { runner.run(); });
  constexpr std::uint32_t kN = 2000;
  std::uint32_t refused = 0;
  std::thread poster([&runner, &refused] {
    for (std::uint32_t i = 1; i <= kN; ++i) {
      while (!runner.post({1, i}).ok()) {  // the queue is small: wait for room, as a task would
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
  EXPECT_EQ(runner.dropped_posts(), refused);  // every refusal was counted, none was lost silently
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
        while (!runner.post({1, i}).ok()) std::this_thread::yield();
      }
    });
  }
  for (std::thread& p : posters) p.join();
  EXPECT_TRUE(Eventually([&got] { return got.count.load() == 3 * kPer; }));
  runner.stop();
  loop.join();
  EXPECT_EQ(got.count.load(), 3 * kPer);
  EXPECT_EQ(got.sum.load(), 3ull * kPer * (kPer + 1) / 2);
}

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
  EXPECT_EQ(runner.rounds(), asleep);  // no rounds while there is nothing to do: it waits, it does not poll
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
  ASSERT_TRUE(runner.once(t0 + 100, [&ran_at](std::uint64_t now) { ran_at.store(now); }).ok());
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
  std::thread loop([&] { runner.run(); done.store(true); });
  ASSERT_TRUE(Eventually([&runner] { return runner.rounds() >= 1; }));
  runner.stop();
  EXPECT_TRUE(Eventually([&done] { return done.load(); }));
  loop.join();
}

TEST(Post, AWatchedPinPostsFromTheInterruptThreadAndTheButtonIsToldOnTheRunnersTask) {
  sim::reset();
  Runner runner;
  tpp::fw::Button button(tpp::fw::Wire{"b", 9, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}, tpp::fw::Button::Pull::Up, 20);
  ASSERT_TRUE(runner.add(button).ok());
  std::atomic<std::uint32_t> presses{0};
  std::atomic<std::thread::id> where{};
  ASSERT_TRUE(runner.watch(button, [&presses, &where](bool pressed) {
    if (pressed) presses.fetch_add(1);
    where.store(std::this_thread::get_id());
  }).ok());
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
