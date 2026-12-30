// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/selftest/runner_selftest3.cc Self-tests of the runner's
 * clock: it never goes back, it sets the time without entering the link, the step after
 * it is a doing step, and set_mtu gets the time of the case. @ingroup link_tests */
#include "gtest/gtest.h"
#include "link/tests/vectors/selftest/selftest_util.h"

namespace linkvec {
namespace {

TEST(RunnerSelf2, ClockNeverGoesBackAndIsPassedOn) {
  fake::Reset();
  EXPECT_TRUE(Passed("case t\n  now 10\n  now 10\n  rx 00\nend\n"));
  EXPECT_EQ(fake::Instance().last_now, 10u);
  EXPECT_TRUE(Has(Failed("case t\n  now 10\n  now 5\nend\n"), "the clock goes back"));
}

TEST(RunnerSelf2, ClockSetsTheTimeAndEntersNothing) {
  fake::Reset();
  EXPECT_TRUE(Passed("case t\n  now 10\n  clock 500\n  clock 500\nend\n"));
  EXPECT_EQ(fake::Instance().log.size(), 1u) << "only the tick of 'now' entered the core";
  EXPECT_EQ(fake::Instance().last_now, 10u);
  fake::Reset();
  EXPECT_TRUE(
      Passed("case t\n  clock 500\n  rx 00\n  now 600\n  clock 700\n  tx -\nend\n"));
  const std::vector<std::string> log = fake::Instance().log;
  ASSERT_EQ(log.size(), 3u);
  EXPECT_EQ(log[0], "receive 00");
  EXPECT_EQ(log[1], "tick");
  EXPECT_EQ(log[2], "poll_send");
  EXPECT_EQ(fake::Instance().last_now, 700u)
      << "the next entry uses the time of the clock step";
  EXPECT_TRUE(Has(Failed("case t\n  clock 10\n  clock 5\nend\n"),
                  "the clock goes back: clock 5 after 10"));
  EXPECT_TRUE(Has(Failed("case t\n  now 10\n  clock 5\nend\n"), "the clock goes back"));
  EXPECT_TRUE(Has(Failed("case t\n  clock 10\n  now 5\nend\n"), "the clock goes back"));
}

TEST(RunnerSelf2, TheClockStepIsNotADoingStepButTheStepAfterItIs) {
  fake::Reset();
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "tick") {
      fake::EmitEvent(TPP_LINK_EV_CAN_SEND, 0);
    }
  };
  const std::string m = Failed("case t\n  now 5\n  clock 6\n  rx 00\nend\n");
  EXPECT_TRUE(Has(m, "demo.linkvec:5:")) << "the failure is at the step after clock";
  EXPECT_TRUE(Has(m, "callbacks not consumed by a 'got' before 'rx 00'"));
  EXPECT_TRUE(Passed(
      "case t\n  now 5\n  clock 6\n  got event CAN_SEND\n  clock 7\n  tx -\nend\n"));
  EXPECT_TRUE(Has(Failed("case t\n  now 5\n  clock 6\nend\n"),
                  "callbacks not consumed by a 'got' before end"));
}

TEST(RunnerSelf2, SetMtuIsCalledWithTheTimeOfTheCase) {
  fake::Reset();
  EXPECT_TRUE(Passed("case t\n  now 7\n  set_mtu 30\nend\n"));
  EXPECT_EQ(fake::Instance().last_now, 7u);
  fake::Reset();
  EXPECT_TRUE(Passed("case t\n  set_mtu 30\n  clock 9\n  set_mtu 40\nend\n"));
  EXPECT_EQ(fake::Instance().last_now, 9u);
  ASSERT_EQ(fake::Instance().log.size(), 2u) << "no tick between: clock entered nothing";
  EXPECT_EQ(fake::Instance().log[1], "set_mtu 40");
}

}  // namespace
}  // namespace linkvec
