// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/changes_test.cpp changes_test.cpp: the changes of a resource
 * go out as one event after the hold, a bouncing input sends one, the gap is a ceiling on
 * the rate, and the snapshot of the link drops what is held. @ingroup fw_core */
#include <gtest/gtest.h>

#include <cstdint>

#include "tpp/firmware/core/changes.hpp"

using tpp::fw::Changes;

namespace {

/// Changes with a hold of 50 ms and a gap of 200 ms.
Changes Made() {
  auto made = Changes::make(50, 200);
  EXPECT_TRUE(made.ok());
  return made.value();
}

TEST(Changes, AGapOfZeroIsRefused) {
  EXPECT_EQ(Changes::make(50, 0).status(), tpp::link::Status::InvalidArgument);
}

TEST(Changes, OneChangeIsDueWhenTheHoldEnds) {
  Changes c = Made();
  EXPECT_EQ(c.next(), UINT64_MAX);
  c.mark(2, 1000);
  EXPECT_EQ(c.next(), 1050u);
  EXPECT_EQ(c.take(1049), 0u);
  EXPECT_EQ(c.take(1050), 1u << 2);
  EXPECT_EQ(c.next(), UINT64_MAX);
}

TEST(Changes, ABouncingInputSendsOneEvent) {
  Changes c = Made();
  for (std::uint64_t t = 1000; t < 1040; t += 5) {
    c.mark(0, t);
  }
  c.mark(3, 1045);
  // The hold runs from the first change, so the delay is bounded.
  EXPECT_EQ(c.next(), 1050u);
  EXPECT_EQ(c.take(1050), (1u << 0) | (1u << 3));
  EXPECT_EQ(c.take(1051), 0u);
}

TEST(Changes, TheGapIsACeilingOnTheRate) {
  Changes c = Made();
  c.mark(0, 1000);
  EXPECT_EQ(c.take(1050), 1u);
  c.mark(0, 1060);
  EXPECT_EQ(c.next(), 1250u);  // the gap after the event at 1050, not the hold
  EXPECT_EQ(c.take(1110), 0u);
  EXPECT_EQ(c.take(1250), 1u);
  c.mark(1, 2000);  // long after: the hold again
  EXPECT_EQ(c.next(), 2050u);
}

TEST(Changes, TheSnapshotDropsWhatIsHeld) {
  Changes c = Made();
  c.mark(4, 1000);
  c.drop();
  EXPECT_EQ(c.held(), 0u);
  EXPECT_EQ(c.next(), UINT64_MAX);
  EXPECT_EQ(c.take(5000), 0u);
}

TEST(Changes, AFieldBeyondThirtyOneAndDefaultChangesSendNothing) {
  Changes c = Made();
  c.mark(32, 1000);
  EXPECT_EQ(c.held(), 0u);
  Changes none;
  none.mark(0, 1000);
  EXPECT_EQ(none.next(), UINT64_MAX);
  EXPECT_EQ(none.take(9000), 0u);
}

}  // namespace
