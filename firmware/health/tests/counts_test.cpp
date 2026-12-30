// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/counts_test.cpp counts_test.cpp: the fault counters in the
 * retained block: kept over a restart, cleared by a power on, not trusted when damaged,
 * and harmless to the crash loop rule. @ingroup fw_health */
#include "gtest/gtest.h"
#include "tpp/firmware/health/counts.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::CountBook;
using tpp::fw::CrashLoop;
namespace sim = tpp::fw::sim;

namespace {
/// One Boot of the chip: the crash loop rule, then the counters.
CountBook Start(tpp_hw_reset reason) {
  CountBook book;
  book.boot(CrashLoop().boot(reason));
  return book;
}

TEST(Counts, AreKeptOverARestartAndClearedByAPowerOn) {
  sim::reset();
  CountBook a = Start(TPP_HW_RESET_POWER_ON);
  a.link_lost();
  a.link_lost();
  CountBook b = Start(TPP_HW_RESET_SOFTWARE);
  EXPECT_EQ(b.restarts(TPP_HW_RESET_POWER_ON), 1);
  EXPECT_EQ(b.restarts(TPP_HW_RESET_SOFTWARE), 1);
  EXPECT_EQ(b.link_losses(), 2);
  const CountBook c = Start(TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(c.restarts(TPP_HW_RESET_WATCHDOG), 1);
  EXPECT_EQ(c.restarts(TPP_HW_RESET_SOFTWARE), 1);
  sim::power_loss();
  const CountBook d = Start(TPP_HW_RESET_POWER_ON);
  EXPECT_EQ(d.restarts(TPP_HW_RESET_WATCHDOG), 0);
  EXPECT_EQ(d.link_losses(), 0);
}

TEST(Counts, ADamagedBlockStartsFromZeroAndTheCrashCountIsNotTouched) {
  sim::reset();
  (void)Start(TPP_HW_RESET_POWER_ON);
  (void)Start(TPP_HW_RESET_CRASH);
  sim::retained()[tpp::fw::kCountsOffset + 12] ^= 0x40;
  const tpp::fw::BootInfo info = CrashLoop().boot(TPP_HW_RESET_CRASH);
  EXPECT_EQ(info.crashes, 2);  // its own check still passes
  CountBook book;
  book.boot(info);
  EXPECT_EQ(book.restarts(TPP_HW_RESET_CRASH), 1);
  EXPECT_EQ(book.restarts(TPP_HW_RESET_POWER_ON), 0);
}

TEST(Counts, WorkWithoutARetainedBlockForOneRun) {
  sim::reset();
  sim::set_retained_size(0);
  CountBook book = Start(TPP_HW_RESET_BROWNOUT);
  book.link_lost();
  EXPECT_EQ(book.restarts(TPP_HW_RESET_BROWNOUT), 1);
  EXPECT_EQ(book.link_losses(), 1);
  sim::reset();
}

}  // namespace
