// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/progress_test.cc Progress ACKs, duplicates and gaps at the
 * receiver (spec.md section 6.2): when they are sent, what they carry, when they are not.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {

// A message of 7 payload bytes in fragments of 2, 2, 2 and 1 bytes (seq 0, channel 1, id
// 32).
static const char* const kFrag[4] = {
    "1310000007"
    "20AABB",
    "13100002CCDD", "13100004EEFF",
    "13100006"
    "11"};

/// The config of a lossy rig with this window.
RigConfig Lossy(std::uint32_t window) {
  RigConfig c;
  c.flags = kLossy;
  c.frag_window = window;
  return c;
}

TEST(Progress, ASenderGetsAProgressAckAfterEveryHalfWindowOfFragments) {
  ResetApp();
  Rig r(Lossy(4));  // ceil(4 / 2) = 2
  r.Open();
  (void)r.Rx(kFrag[0]);
  EXPECT_EQ(r.Tx(), "-");
  (void)r.Rx(kFrag[1]);
  EXPECT_EQ(r.Tx(), "21100004");
  (void)r.Rx(kFrag[2]);
  EXPECT_EQ(r.Tx(), "-");  // the counter was reset by the progress ACK
  (void)r.Rx(kFrag[3]);
  EXPECT_EQ(r.Tx(),
            "201000");  // the completing fragment gets the final ACK, not a progress ACK
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].payload,
            (Bytes{0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11}));
}

TEST(Progress, AWindowOfOneAcknowledgesEveryFragment) {
  ResetApp();
  Rig r(Lossy(1));
  r.Open();
  (void)r.Rx(kFrag[0]);
  EXPECT_EQ(r.Tx(), "21100002");
  (void)r.Rx(kFrag[1]);
  EXPECT_EQ(r.Tx(), "21100004");
}

TEST(Progress, WhenBothSidesAreReliableThereAreNoProgressAcks) {
  ResetApp();
  RigConfig c;
  c.frag_window = 1;
  Rig r(c);
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx(kFrag[0]);        // even a duplicate
  (void)r.Rx("13100008CCDD");  // and a gap
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_stale_seq, 1U);
  EXPECT_COUNT(r, drop_gap, 1U);
}

TEST(Progress, ADuplicateIsDroppedCountedAndAnsweredWithTheProgressAckAndResetsTheCount) {
  ResetApp();
  Rig r(Lossy(4));
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx(kFrag[0]);  // a repeat of the first fragment
  EXPECT_EQ(r.Tx(), "21100002");
  EXPECT_COUNT(r, drop_stale_seq, 1U);
  (void)r.Rx(kFrag[1]);  // count 1 after the reset
  EXPECT_EQ(r.Tx(), "-");
  (void)r.Rx(kFrag[1]);  // a duplicate of a continuation
  EXPECT_EQ(r.Tx(), "21100004");
  EXPECT_COUNT(r, drop_stale_seq, 2U);
}

TEST(Progress, ADuplicateThatReachesBeyondNextOffsetIsStillADuplicate) {
  ResetApp();
  Rig r(Lossy(4));
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx("13100001CCDDEE");  // offset 1 < next_offset 2, three bytes
  EXPECT_EQ(r.Tx(), "21100002");
  EXPECT_COUNT(r, drop_stale_seq, 1U);
}

TEST(Progress, AGapIsDroppedCountedAndAnsweredWithTheProgressAck) {
  ResetApp();
  Rig r(Lossy(4));
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx(kFrag[2]);  // offset 4, next_offset 2
  EXPECT_COUNT(r, drop_gap, 1U);
  EXPECT_EQ(r.Tx(), "21100002");
  (void)r.Rx(kFrag[1]);  // the missing one: accepted
  (void)r.Rx(kFrag[2]);
  (void)r.Rx(kFrag[3]);
  EXPECT_EQ(r.Tx(), "201000");
}

TEST(Progress, TwoProgressAcksInARowAreOnePendingAckWithTheLatestOffset) {
  ResetApp();
  Rig r(Lossy(1));
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx(kFrag[1]);
  EXPECT_EQ(r.Tx(), "21100004");
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Progress, TheFinalAckSupersedesAPendingProgressAck) {
  ResetApp();
  Rig r(Lossy(1));
  r.Open();
  (void)r.Rx(kFrag[0]);
  (void)r.Rx(kFrag[1]);
  (void)r.Rx(kFrag[2]);
  (void)r.Rx(kFrag[3]);
  EXPECT_EQ(r.Tx(), "201000");
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Progress, AGapInABestEffortMessageFreesTheSlotAndNothingIsAcknowledged) {
  ResetApp();
  Rig r(Lossy(1));
  r.Open();
  (void)r.Rx(
      "1110000007"
      "20AABB");
  (void)r.Rx("11100004EEFF");  // offset 4, next_offset 2
  EXPECT_COUNT(r, drop_gap, 1U);
  (void)r.Rx("11100002CCDD");  // the slot is gone
  EXPECT_COUNT(r, drop_no_slot, 1U);
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Progress, ABestEffortMessageIsReassembledWithoutAnyAck) {
  ResetApp();
  Rig r(Lossy(1));
  r.Open();
  (void)r.Rx(
      "1110000005"
      "20AABB");
  (void)r.Rx("11100002CCDD");
  (void)r.Rx("11100004EE");
  EXPECT_EQ(r.Tx(), "-");
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].ackreq, 0U);
}
}  // namespace
}  // namespace tpp_test
