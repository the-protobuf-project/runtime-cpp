// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/kept_log_test.cpp kept_log_test.cpp: the kept lines of the
 * log on the simulated chip: written, a watchdog reset or a crash, read with the reset
 * reason beside them; what a power on, a torn line, a full block and a small block do.
 * @ingroup fw_health */
#include <cstring>
#include <memory>
#include <string>

#include "gtest/gtest.h"
#include "tpp/firmware/health/kept_log.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::CrashLoop;
using tpp::fw::KeptLog;
using tpp::fw::LogLevel;
using tpp::fw::LogRing;
namespace sim = tpp::fw::sim;

namespace {
/// What one start of the chip holds: the ring, with the kept log behind it, as
/// DeviceService wires them.
struct Start {
  KeptLog kept;  ///< The kept lines.
  LogRing log;   ///< The log in RAM.
};
/// One Boot: the crash loop rule, the kept log, its lines put into a new ring, and the
/// ring keeping from then on.
std::unique_ptr<Start> Boot(tpp_hw_reset reason) {
  auto s = std::make_unique<Start>();
  s->kept.boot(CrashLoop().boot(reason));
  for (std::uint32_t i = 0; i < s->kept.found(); ++i) {
    const tpp::fw::LogEntry e = s->kept.line(i);
    if (e.has_value) {
      s->log.add(e.level, e.text, e.value);
    } else {
      s->log.add(e.level, e.text);
    }
  }
  s->log.keep_in(&s->kept);
  return s;
}
/// The i-th line that boot() found, as text.
std::string Found(const KeptLog& kept, std::uint32_t i) {
  char text[40];
  (void)LogRing::Print(kept.line(i), text);
  return text;
}

TEST(KeptLog, ErrorAndWarnLinesSurviveAWatchdogResetWithTheReasonAfterThem) {
  sim::reset();
  auto first = Boot(TPP_HW_RESET_POWER_ON);
  EXPECT_EQ(first->kept.slots(), KeptLog::kLines);
  EXPECT_EQ(first->kept.found(), 0u);
  first->log.add(LogLevel::Info, "link open");  // not kept
  first->log.add(LogLevel::Warn, "link lost");
  first->log.add(LogLevel::Error, "store failures", 3);
  first.reset();
  sim::warm_restart();
  sim::set_reset_reason(TPP_HW_RESET_WATCHDOG);
  auto second = Boot(TPP_HW_RESET_WATCHDOG);
  ASSERT_EQ(second->kept.found(), 3u);
  EXPECT_EQ(Found(second->kept, 0), "link lost");
  EXPECT_EQ(Found(second->kept, 1), "store failures 3");
  EXPECT_EQ(Found(second->kept, 2),
            "restart, reason " + std::to_string(TPP_HW_RESET_WATCHDOG));
  EXPECT_EQ(second->kept.line(1).level, LogLevel::Error);
  const tpp::fw::LogEntry* oldest =
      second->log.after(0);  // the reader of the log sees them as its first lines
  ASSERT_NE(oldest, nullptr);
  EXPECT_STREQ(oldest->text, "link lost");
  EXPECT_EQ(second->log.size(), 3u);
}

TEST(KeptLog, ACrashLoopWithNoNewLinesAddsNoMoreRestartLines) {
  sim::reset();
  Boot(TPP_HW_RESET_POWER_ON)->log.add(LogLevel::Error, "panic soon");
  for (int i = 0; i < 3; ++i) {
    Boot(TPP_HW_RESET_CRASH).reset();
  }
  auto last = Boot(TPP_HW_RESET_CRASH);
  ASSERT_EQ(last->kept.found(), 2u);
  EXPECT_EQ(Found(last->kept, 0), "panic soon");
  EXPECT_EQ(Found(last->kept, 1),
            "restart, reason " + std::to_string(TPP_HW_RESET_CRASH));
}

TEST(KeptLog, APowerOnStartsEmpty) {
  sim::reset();
  Boot(TPP_HW_RESET_POWER_ON)->log.add(LogLevel::Error, "gone");
  EXPECT_EQ(Boot(TPP_HW_RESET_POWER_ON)->kept.found(), 0u);
}

TEST(KeptLog, AFullBlockKeepsTheNewestAndALongTextIsCut) {
  sim::reset();
  auto first = Boot(TPP_HW_RESET_POWER_ON);
  for (int i = 0; i < 10; ++i) {
    first->log.add(LogLevel::Warn, "warn", i);
  }
  first->log.add(LogLevel::Error, "a text that is far longer than a slot");
  first.reset();
  auto second = Boot(TPP_HW_RESET_SOFTWARE);
  ASSERT_EQ(second->kept.found(),
            KeptLog::kLines);  // the restart line took the place of the oldest
  EXPECT_EQ(Found(second->kept, 0), "warn 6");
  EXPECT_EQ(Found(second->kept, 3), "warn 9");
  EXPECT_EQ(Found(second->kept, 4), "a text that is far");
  EXPECT_EQ(Found(second->kept, 5),
            "restart, reason " + std::to_string(TPP_HW_RESET_SOFTWARE));
  second.reset();
  auto third =
      Boot(TPP_HW_RESET_SOFTWARE);  // read again: the same lines, in the same order
  ASSERT_EQ(third->kept.found(), KeptLog::kLines);
  EXPECT_EQ(Found(third->kept, 0), "warn 6");
}

TEST(KeptLog, ATornLineIsDroppedAndTheOthersStay) {
  sim::reset();
  auto first = Boot(TPP_HW_RESET_POWER_ON);
  first->log.add(LogLevel::Error, "one");
  first->log.add(LogLevel::Error, "two");
  first.reset();
  sim::retained()[tpp::fw::kKeptOffset + sizeof(tpp::fw::RetainedLine) + 12] ^=
      0x01;  // the restart came in the middle of writing "two"
  auto second = Boot(TPP_HW_RESET_CRASH);
  ASSERT_EQ(second->kept.found(), 2u);
  EXPECT_EQ(Found(second->kept, 0), "one");
  EXPECT_EQ(Found(second->kept, 1),
            "restart, reason " + std::to_string(TPP_HW_RESET_CRASH));
}

TEST(KeptLog, ASmallBlockKeepsWhatFitsAndNoBlockKeepsNothing) {
  sim::reset();
  sim::set_retained_size(tpp::fw::kKeptOffset + 2 * sizeof(tpp::fw::RetainedLine));
  auto first = Boot(TPP_HW_RESET_POWER_ON);
  EXPECT_EQ(first->kept.slots(), 2u);
  first->log.add(LogLevel::Error, "a");
  first->log.add(LogLevel::Error, "b");
  first->log.add(LogLevel::Error, "c");
  first.reset();
  auto second = Boot(TPP_HW_RESET_WATCHDOG);
  ASSERT_EQ(second->kept.found(), 2u);
  EXPECT_EQ(Found(second->kept, 0), "c");
  second.reset();
  sim::set_retained_size(0);
  auto none = Boot(TPP_HW_RESET_WATCHDOG);
  EXPECT_EQ(none->kept.slots(), 0u);
  none->log.add(LogLevel::Error, "nowhere");  // no block: the ring still works
  EXPECT_EQ(none->log.size(), 1u);
}

}  // namespace
