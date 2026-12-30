// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/receive_test.cc The receive side of the channel layer
 * (spec.md sections 5.1 to 5.4, 6.2): sequence rules, admission, reassembly, progress
 * ACKs. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
TEST(Receive, AWholeAcknowledgedMessageIsDeliveredAndAnswered) {
  ResetApp();
  Rig r;
  r.Open();
  EXPECT_EQ(r.Rx("1210002001"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "201000");
  EXPECT_EQ(r.Tx(), "-");
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].channel, 1U);
  EXPECT_EQ(App().delivered[0].id, 32U);
  EXPECT_EQ(App().delivered[0].payload, Bytes{0x01});
}

TEST(Receive, ARepeatOfTheFinishedMessageRepeatsItsAckAndIsNotDeliveredAgain) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("1210002001");
  EXPECT_EQ(r.Tx(), "201000");
  (void)r.Rx("1210002001");
  EXPECT_EQ(r.Tx(), "201000");
  EXPECT_EQ(App().delivered.size(), 1U);
  EXPECT_COUNT(r, drop_stale_seq, 1U);
}

TEST(Receive, AnyOtherSeqIsStaleAndNotAnswered) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("1210002001");
  (void)r.Tx();
  (void)r.Rx("1210052001");  // d = 5
  (void)r.Rx("12100A2001");  // d = 10
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_stale_seq, 2U);
  EXPECT_EQ(App().delivered.size(), 1U);
  (void)r.Rx("1210012001");  // d = 0: the next message
  EXPECT_EQ(r.Tx(), "201001");
  EXPECT_EQ(App().delivered.size(), 2U);
}

TEST(Receive, BestEffortHasItsOwnSequenceSpaceAndWindow) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("1010002001");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(App().delivered.size(), 1U);
  (void)r.Rx("1010002001");  // the same seq: stale
  (void)r.Rx("1010F52001");  // 11 behind the last one: stale (window 16)
  EXPECT_EQ(App().delivered.size(), 1U);
  EXPECT_COUNT(r, drop_stale_seq, 2U);
  (void)r.Rx("1010EF2001");  // 17 behind: new
  EXPECT_EQ(App().delivered.size(), 2U);
  (void)r.Rx("1210002001");  // the acknowledged space is independent
  EXPECT_EQ(r.Tx(), "201000");
}

TEST(Receive, AnAbsentChannelGetsOneGlobalUnsupportedAnswerAfterTheRealAcks) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("1290072001");  // channel 9 does not exist (4 channels)
  (void)r.Rx("1210002001");
  EXPECT_EQ(r.Tx(), "201000");
  EXPECT_EQ(r.Tx(), "209407");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_no_channel, 1U);
  (void)r.Rx("12B0032001");  // a newer one replaces an older one that was not sent yet
  (void)r.Rx("12900A2001");
  EXPECT_EQ(r.Tx(), "20940A");
  (void)r.Rx("1090112001");  // best effort: dropped, never answered
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_no_channel, 4U);
}

TEST(Receive, PacketsThatBreakTheAckreqColumnAreProtocolDrops) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("1011002001");      // REQUEST needs ACKREQ
  (void)r.Rx("12020000");        // CLOSE must not have it
  (void)r.Rx("100100");          // PING needs it
  (void)r.Rx("11000000011200");  // a best-effort fragment on channel 0
  EXPECT_COUNT(r, drop_protocol, 4U);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

TEST(Receive, ApplicationChannelsAreNotOpenBeforeThePeersSetupIsProcessed) {
  ResetApp();
  Rig r;
  r.Establish();
  (void)r.Rx("1210002001");
  EXPECT_EQ(r.Tx(), "201500");
  EXPECT_COUNT(r, refused_not_open, 1U);
  EXPECT_TRUE(App().delivered.empty());
}

TEST(Receive, MalformedAndUnsupportedHeadersAreRefused) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "121000"
      "0001");  // id 0
  EXPECT_EQ(r.Tx(), "201700");
  (void)r.Rx("1214012001");  // kind 4
  EXPECT_EQ(r.Tx(), "201401");
  (void)r.Rx(
      "13100200"
      "05"
      "20");  // a first fragment with nothing after the header: MALFORMED
  EXPECT_EQ(r.Tx(), "201702");
  EXPECT_COUNT(r, refused_malformed, 2U);
  EXPECT_COUNT(r, refused_unsupported, 1U);
}

TEST(Receive, ATooLargeMessageIsRefusedWithoutAKeptSlot) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000081"
      "0820AA");  // total_len 1025 > max_message 1024
  EXPECT_EQ(r.Tx(), "201200");
  EXPECT_COUNT(r, refused_too_large, 1U);
}

TEST(Receive, AFirstFragmentWithMoreThanTotalLenIsDroppedAndTouchesNoSequenceState) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000001"
      "20AABB");  // total_len 1, payload 2
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, drop_bad_fragment, 1U);
  (void)r.Rx("1210002001");  // seq 0 is still the current one
  EXPECT_EQ(r.Tx(), "201000");
  (void)r.Rx("1010002001");  // best effort, with the same defect: it does not set the
                             // last seq either
  EXPECT_EQ(App().delivered.size(), 2U);
}

TEST(Receive, FragmentsAreReassembledInOrderAndTheLastOneGetsTheFinalAck) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");
  (void)r.Rx("13100002CCDD");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_TRUE(App().delivered.empty());
  (void)r.Rx("13100004EE");
  EXPECT_EQ(r.Tx(), "201000");
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].payload, (Bytes{0xAA, 0xBB, 0xCC, 0xDD, 0xEE}));
}

TEST(Receive, AFragmentThatFitsTheMessageWhollyIsDeliveredLikeAWholeMessage) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000001"
      "2001");  // FRAG with offset 0 and payload = total_len
  EXPECT_EQ(r.Tx(), "201000");
  EXPECT_EQ(App().delivered.size(), 1U);
}
}  // namespace
}  // namespace tpp_test
