// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/alarms_test.cpp alarms_test.cpp: the alarm table and the
 * alarms of the runner: once, every, cancel, a full table, a handler that sets or
 * cancels, and the time the round says to come back. @ingroup fw_core */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::AlarmId;
using tpp::fw::AlarmTable;
using tpp::fw::Runner;
using tpp::link::Status;

namespace {
/// A started runner with no link, no wiring and no parts: the alarms and nothing else.
struct Bare {
  Runner runner;  ///< The runner.
  Bare() {
    tpp::fw::sim::reset();
    (void)runner.start(1000);
  }
};

TEST(Alarms, OnceRunsOnceAtItsTime) {
  Bare b;
  int runs = 0;
  ASSERT_TRUE(b.runner.once(1500, [&runs](std::uint64_t) { ++runs; }).ok());
  EXPECT_EQ(b.runner.run_due(1001), 1500u);  // come back at the alarm
  EXPECT_EQ(runs, 0);
  EXPECT_EQ(b.runner.run_due(1499), 1500u);
  EXPECT_EQ(b.runner.run_due(1500), UINT64_MAX);  // it ran and nothing else is due
  EXPECT_EQ(runs, 1);
  EXPECT_EQ(b.runner.run_due(9000), UINT64_MAX);
  EXPECT_EQ(runs, 1);
}

TEST(Alarms, AnAlarmInThePastRunsAtTheNextRound) {
  Bare b;
  int runs = 0;
  ASSERT_TRUE(b.runner.once(10, [&runs](std::uint64_t) { ++runs; }).ok());
  b.runner.run_due(1001);
  EXPECT_EQ(runs, 1);
}

TEST(Alarms, EveryRunsOnTimeAndTheRoundSaysWhenNext) {
  Bare b;
  int runs = 0;
  const std::uint64_t t0 = b.runner.now();
  const auto id = b.runner.every(1000, [&runs](std::uint64_t) { ++runs; });
  ASSERT_TRUE(id.ok());
  EXPECT_EQ(b.runner.run_due(t0 + 1), t0 + 1000);
  for (std::uint32_t n = 1; n <= 5; ++n) {
    const std::uint64_t due = t0 + (std::uint64_t{1000} * n);
    EXPECT_EQ(b.runner.run_due(due - 1), due);
    EXPECT_EQ(runs, static_cast<int>(n) - 1);
    EXPECT_EQ(b.runner.run_due(due), due + 1000);
    EXPECT_EQ(runs, static_cast<int>(n));
  }
  EXPECT_TRUE(b.runner.cancel(id.value()).ok());
  EXPECT_EQ(b.runner.cancel(id.value()), Status::NotFound);
  EXPECT_EQ(b.runner.run_due(t0 + 5500), UINT64_MAX);
}

TEST(Alarms, AMissedRepeatingAlarmRunsOnceAndKeepsItsBeat) {
  Bare b;
  int runs = 0;
  const std::uint64_t t0 = b.runner.now();
  ASSERT_TRUE(b.runner.every(100, [&runs](std::uint64_t) { ++runs; }).ok());
  EXPECT_EQ(
      b.runner.run_due(t0 + 1050),
      t0 + 1100);  // ten beats were missed: one run, and the next beat is on the grid
  EXPECT_EQ(runs, 1);
}

TEST(Alarms, EveryZeroIsRefusedAndAFullTableIsWouldBlock) {
  Bare b;
  EXPECT_EQ(b.runner.every(0, [](std::uint64_t) {}).status(), Status::InvalidArgument);
  for (std::size_t i = 0; i < AlarmTable::kMax; ++i) {
    ASSERT_TRUE(b.runner.once(5000 + i, [](std::uint64_t) {}).ok());
  }
  EXPECT_EQ(b.runner.once(5000, [](std::uint64_t) {}).status(), Status::WouldBlock);
  b.runner.run_due(6000);  // they all ran: the table is free again
  EXPECT_TRUE(b.runner.once(7000, [](std::uint64_t) {}).ok());
}

TEST(Alarms, AnOldHandleIsUselessWhenTheSlotIsUsedAgain) {
  Bare b;
  const auto first = b.runner.once(1100, [](std::uint64_t) {});
  ASSERT_TRUE(first.ok());
  b.runner.run_due(1100);  // it ran: the slot is free
  const auto second = b.runner.once(2000, [](std::uint64_t) {});
  ASSERT_TRUE(second.ok());
  EXPECT_NE(first.value(), second.value());
  EXPECT_EQ(b.runner.cancel(first.value()), Status::NotFound);
  EXPECT_EQ(b.runner.cancel(0), Status::NotFound);
  EXPECT_TRUE(b.runner.cancel(second.value()).ok());
}

TEST(Alarms, AHandlerMaySetAnotherAlarmAndCancelOne) {
  Bare b;
  int inner = 0;
  int cancelled = 0;
  const auto victim = b.runner.once(2000, [&cancelled](std::uint64_t) { ++cancelled; });
  ASSERT_TRUE(victim.ok());
  Runner* r = &b.runner;
  const AlarmId v = victim.value();
  ASSERT_TRUE(r->once(1100, [r, v, &inner](std::uint64_t now) {
                 (void)r->once(now + 50, [&inner](std::uint64_t) { ++inner; });
                 (void)r->cancel(v);
               }).ok());
  EXPECT_EQ(b.runner.run_due(1100), 1150u);
  EXPECT_EQ(b.runner.run_due(1150), UINT64_MAX);
  EXPECT_EQ(inner, 1);
  EXPECT_EQ(cancelled, 0);
}

TEST(Alarms, TheTableCountsItsAlarms) {
  AlarmTable t;
  EXPECT_EQ(t.count(), 0u);
  EXPECT_EQ(t.next(), UINT64_MAX);
  const auto id = t.set(50, 0, [](std::uint64_t) {});
  ASSERT_TRUE(id.ok());
  EXPECT_EQ(t.count(), 1u);
  EXPECT_EQ(t.next(), 50u);
  t.run(60);
  EXPECT_EQ(t.count(), 0u);
}

}  // namespace
