// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/log_ring_test.cpp log_ring_test.cpp: the log ring:
 * numbers, reading on, what a full ring drops, the level, the wrap of the number, and the
 * text of a line. @ingroup fw_health */
#include "gtest/gtest.h"
#include "tpp/firmware/health/log_ring.hpp"

using tpp::fw::LogEntry;
using tpp::fw::LogLevel;
using tpp::fw::LogRing;

namespace {

TEST(LogRing, AReaderGoesOnFromTheNumberItHas) {
  LogRing log;
  EXPECT_EQ(log.after(0), nullptr);
  log.add(LogLevel::Info, "one");
  log.add(LogLevel::Warn, "two", 7);
  ASSERT_NE(log.after(0), nullptr);
  EXPECT_EQ(log.after(0)->sequence, 1u);
  ASSERT_NE(log.after(1), nullptr);
  EXPECT_EQ(log.after(1)->sequence, 2u);
  EXPECT_EQ(log.after(1)->level, LogLevel::Warn);
  EXPECT_EQ(log.after(2), nullptr);
  ASSERT_NE(log.after(500),
            nullptr);  // a number from before a restart: start again at the oldest
  EXPECT_EQ(log.after(500)->sequence, 1u);
}

TEST(LogRing, AFullRingDropsTheOldestAndTheGapShows) {
  LogRing log;
  for (std::uint32_t i = 0; i < LogRing::kLines + 5; ++i) {
    log.add(LogLevel::Info, "line");
  }
  EXPECT_EQ(log.size(), LogRing::kLines);
  EXPECT_EQ(log.after(0)->sequence, 6u);
  EXPECT_EQ(log.after(2)->sequence, 6u);  // 3 to 5 are gone
  EXPECT_EQ(log.after(6)->sequence, 7u);
  EXPECT_EQ(log.after(LogRing::kLines + 5), nullptr);
}

TEST(LogRing, TheLevelDropsWhatIsLessImportant) {
  LogRing log;
  log.add(LogLevel::Debug, "not at Info");
  EXPECT_EQ(log.size(), 0u);
  log.set_level(LogLevel::Error);
  log.add(LogLevel::Warn, "no");
  log.add(LogLevel::Error, "yes");
  EXPECT_EQ(log.size(), 1u);
  log.set_level(LogLevel::Off);
  log.add(LogLevel::Error, "no");
  EXPECT_EQ(log.size(), 1u);
}

TEST(LogRing, PrintsTheNumberAndCutsWhatDoesNotFit) {
  char text[16];
  EXPECT_EQ(LogRing::Print(LogEntry{1, "pin", 19, true, LogLevel::Info}, text), 6u);
  EXPECT_STREQ(text, "pin 19");
  (void)LogRing::Print(LogEntry{1, "t", INT32_MIN, true, LogLevel::Info}, text);
  EXPECT_STREQ(text, "t -2147483648");
  (void)LogRing::Print(LogEntry{1, "v", 0, true, LogLevel::Info}, text);
  EXPECT_STREQ(text, "v 0");
  EXPECT_EQ(
      LogRing::Print(LogEntry{1, "a text that is far too long", 0, false, LogLevel::Info},
                     text),
      15u);
  EXPECT_STREQ(text, "a text that is ");
  EXPECT_EQ(LogRing::Print(LogEntry{1, "x", 0, false, LogLevel::Info}, std::span<char>()),
            0u);
}

}  // namespace
