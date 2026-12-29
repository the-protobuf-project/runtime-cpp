// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/core/tests/drop_test.cpp drop_test.cpp: a full queue drops the newest change of a watched button; the runner then looks at the pin again, so the application still learns the true state. @ingroup fw_core */
#include "more_app.hpp"
#include "rig.hpp"

using tpp::fw::Record;
using tpp::fw::Runner;
using tpp_fw_test::kPressPin;
namespace sim = tpp::fw::sim;
using Device = tpp_fw_test::Rig<tpp_fw_test::MoreDevice>;

namespace {
/// Starts r with the button up.
void Ready(Device& r) {
  sim::reset();
  ASSERT_TRUE(sim::set_input(kPressPin, 1));
  ASSERT_TRUE(r.Start(false));
  r.RunFor(50);
}
/// Fills the queue with records of the application.
void Fill(Device& r) {
  while (r.runner.post(Record{1, 0}).ok()) {
  }
}
}  // namespace

TEST(Drop, ALostPressAndALostReleaseAreFoundAgain) {
  Device r;
  Ready(r);
  Fill(r);
  ASSERT_TRUE(sim::set_input(kPressPin, 0));  // no room: dropped
  r.RunFor(100);
  EXPECT_EQ(r.app.pressed, 1);
  EXPECT_EQ(r.app.released, 0);
  Fill(r);
  ASSERT_TRUE(sim::set_input(kPressPin, 1));
  r.RunFor(100);
  EXPECT_EQ(r.app.pressed, 1);
  EXPECT_EQ(r.app.released, 1);
}

TEST(Drop, AQueueThatIsAlwaysFullDoesNotPutTheAnswerOffForEver) {
  Device r;
  Ready(r);
  Fill(r);
  ASSERT_TRUE(sim::set_input(kPressPin, 0));
  for (int i = 0; i < 100; ++i) {
    Fill(r);
    r.RunFor(1);
  }
  EXPECT_EQ(r.app.pressed, 1);
}

TEST(Drop, OfOtherRecordsIsNoEventOfAButton) {
  Device r;
  Ready(r);
  Fill(r);
  r.RunFor(100);
  EXPECT_GT(r.runner.dropped_posts(), 0u);
  EXPECT_EQ(r.app.pressed + r.app.released, 0);
}
