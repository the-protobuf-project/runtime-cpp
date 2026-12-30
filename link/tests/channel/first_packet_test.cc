// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/first_packet_test.cc A final ACK matches only when a packet
 * of the message in flight was taken (spec.md section 6.3, the row "final ACK"): a
 * message that waits for its first packet, a resend after BUSY included, matches nothing
 * (UNSOLICITED_ACK), a progress ACK neither. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
/// The bytes 0 to 19.
Bytes Twenty() {
  Bytes b;
  for (std::uint8_t i = 0; i < 20; ++i) {
    b.push_back(i);
  }
  return b;
}

TEST(FirstPacket, AFinalAckBeforeTheFirstPacketWasTakenMatchesNothing) {
  ResetApp();
  Rig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  (void)r.Rx("201000");  // the right seq, but nothing of the message was taken
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_TRUE(r.results.empty());
  EXPECT_TRUE(App().ended.empty());
  EXPECT_EQ(r.Tx(), "1210002001");  // the message is still there
  EXPECT_NE(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE);
  (void)r.Rx("201000");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, 0U);
}

TEST(FirstPacket, AMessageWithoutPayloadWaitsForItsFirstPacketToo) {
  ResetApp();
  Rig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{}, true), TPP_LINK_OK);
  (void)r.Rx("201000");
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_TRUE(r.results.empty());
  EXPECT_EQ(r.Tx(), "12100020");
  (void)r.Rx("201000");
  EXPECT_EQ(r.results.size(), 1U);
}

TEST(FirstPacket, AnyFinalStatusBeforeTheFirstPacketMatchesNothing) {
  ResetApp();
  Rig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  (void)r.Rx("201400");  // MALFORMED, BUSY and the rest would have ended or delayed it
  (void)r.Rx("201100");  // BUSY
  EXPECT_COUNT(r, drop_unsolicited_ack, 2U);
  EXPECT_TRUE(App().ended.empty());
  EXPECT_EQ(r.Tx(), "1210002001");
}

TEST(FirstPacket, TheResendAfterBusyWaitsForItsFirstPacket) {
  ResetApp();
  Rig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210002001");
  (void)r.Rx("201100");  // BUSY: seq 0 is consumed
  r.At(r.now + 100);     // the delay is over: the same message is queued again with seq 1
  (void)r.Rx("201001");  // the ACK of seq 1 before its first packet
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_TRUE(r.results.empty());
  EXPECT_EQ(r.Tx(), "1210012001");
  (void)r.Rx("201001");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, 0U);
}

TEST(FirstPacket, AProgressAckBeforeTheFirstPacketIsUnsolicited) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Twenty(), true), TPP_LINK_OK);
  (void)r.Rx("2110000E");  // offset 14 of a message of which nothing was sent
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_COUNT(r, drop_bad_ack, 0U);
  EXPECT_EQ(r.Tx(),
            "13100000"
            "14"
            "20"
            "000102030405060708090A0B0C0D");
  (void)r.Rx("2110000E");  // now it is a real progress ACK
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_EQ(r.Tx(),
            "1310000E"
            "0E0F10111213");
}

TEST(FirstPacket, AMessageWhoseRetransmissionIsDueHadItsFirstPacketTaken) {
  ResetApp();
  Rig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210002001");
  r.At(r.now + 2000);  // the timer expired; the retransmission is not taken yet
  (void)r.Rx("201000");
  EXPECT_COUNT(r, drop_unsolicited_ack, 0U);
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.Tx(), "-");
}
}  // namespace
}  // namespace tpp_test
