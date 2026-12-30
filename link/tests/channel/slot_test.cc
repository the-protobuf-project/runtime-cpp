// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/slot_test.cc The reassembly slots of the channel layer
 * (spec.md section 6.2): a missing slot, the pool, the timeout, the application's answer.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
TEST(Receive, AContinuationWithoutASlotIsAnsweredBusyAndTheCopiesRepeatIt) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("13100002CCDD");
  EXPECT_EQ(r.Tx(), "201100");
  EXPECT_COUNT(r, refused_busy, 1U);
  (void)r.Rx("13100002CCDD");  // d = 255: the same answer, nothing counted again
  EXPECT_EQ(r.Tx(), "201100");
  EXPECT_COUNT(r, refused_busy, 1U);
  (void)r.Rx("11100102CCDD");  // best effort: dropped, NO_SLOT
  EXPECT_COUNT(r, drop_no_slot, 1U);
}

TEST(Receive, ABestEffortContinuationWithoutASlotIsDroppedNoSlot) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("11100002CCDD");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_no_slot, 1U);
}

TEST(Receive, WhenThePoolIsHeldANewFragmentedMessageIsAnsweredBusy) {
  ResetApp();
  RigConfig c;
  c.rx_slots = 1;
  Rig r(c);
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");
  (void)r.Rx(
      "1320000005"
      "20AABB");  // channel 2: the pool of channels 1..3 is one slot
  EXPECT_EQ(r.Tx(), "202100");
  (void)r.Rx("1210002001");     // a whole message needs no slot
  EXPECT_EQ(r.Tx(), "201000");  // channel 1 still has its slot: the whole message frees
                                // it and is delivered
}

TEST(Receive, TheReassemblyTimeoutFreesTheSlotSilentlyAndDoesNotConsumeTheSeq) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");
  r.At(1000 + 2999);
  (void)r.Rx("13100002CCDD");  // restarts the timer
  r.At(1000 + 2999 + 2999);
  EXPECT_EQ(r.Tx(), "-");
  r.At(1000 + 2999 + 3000);
  (void)r.Rx("13100004EE");  // the slot is gone: BUSY
  EXPECT_EQ(r.Tx(), "201100");
  EXPECT_COUNT(r, refused_busy, 1U);
}

TEST(Receive, ACompleteMessageOfTheSameKeyFreesTheSlot) {
  ResetApp();
  RigConfig c;
  c.rx_slots = 1;
  Rig r(c);
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");
  (void)r.Rx("1210002001");  // same channel, ACKREQ and seq: the slot is freed
  EXPECT_EQ(r.Tx(), "201000");
  (void)r.Rx(
      "1320000005"
      "20AABB");  // the slot is free for another channel
  EXPECT_EQ(r.Tx(), "-");
}

// spec.md section 6.2 row 1: offset 0 and payload length = total_len is a whole message,
// even over an open slot of the same key and seq: it is delivered like a whole message,
// the slot is freed, and the next message of the key finds it free.
TEST(Receive, ACompleteFragmentOverAnOpenSlotIsDeliveredAndFreesTheSlot) {
  ResetApp();
  RigConfig c;
  c.rx_slots = 1;
  Rig r(c);
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");  // channel 1, seq 0, total_len 5: the slot is open with 2 bytes
  ASSERT_EQ(App().delivered.size(), 0U);
  (void)r.Rx(
      "1310000001"
      "2001");  // the same key and seq, offset 0, one byte of total_len 1: complete in
                // one packet
  EXPECT_EQ(r.Tx(), "201000");
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].payload, (Bytes{0x01}));
  EXPECT_COUNT(r, drop_stale_seq, 0U);
  (void)r.Rx(
      "1320000005"
      "20AABB");  // the only slot of the pool is free again: channel 2 takes it, no BUSY
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, refused_busy, 0U);
}

TEST(Receive, TheApplicationsAnswerIsTheFinalStatus) {
  ResetApp();
  Rig r;
  r.Open();
  App().deliver_status = 6;  // NO_HANDLER
  (void)r.Rx("1210002001");
  EXPECT_EQ(r.Tx(), "201600");
  EXPECT_COUNT(r, refused_no_handler, 1U);
  App().admit_status = 3;  // UNKNOWN_ID
  (void)r.Rx("1210012001");
  EXPECT_EQ(r.Tx(), "201301");
  EXPECT_COUNT(r, refused_unknown_id, 1U);
}
}  // namespace
}  // namespace tpp_test
