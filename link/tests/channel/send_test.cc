// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/channel/send_test.cc The send side of the channel layer (spec.md sections 6.1, 6.3, 6.6, 6.7): one acknowledged message in flight, fragmenting, the window,
 * best effort, the CAN_SEND event, BUSY and the ACK rows. The tests of BUSY and the other final ACK rows are in send_busy_test.cc. @ingroup link_tests */
#include <cstdint>
#include <cstdio>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
// 20 payload bytes 00..13: at 20-byte packets the first fragment holds 14 (3 + offset + total_len + header 1 = 6 bytes), the second 6.
Bytes Twenty() {
  Bytes b;
  for (std::uint8_t i = 0; i < 20; ++i) {
    b.push_back(i);
  }
  return b;
}

TEST(Send, AnAcknowledgedPublishIsOneMessageInFlightAndTheNextWaits) {
  ResetApp();
  Rig r;
  r.Open();
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210002001");
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x02}, true), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_COUNT(r, would_block, 1U);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 0U);
  (void)r.Rx("201000");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, 0U);
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 1U);
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x02}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210012002");  // the next seq of the acknowledged space
}

TEST(Send, CanSendIsReportedOnceAndOnlyAfterAWouldBlock) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Tx();
  (void)r.Rx("201000");
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 0U);  // nothing was refused: no event
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Publish(1, 32, Bytes{0x01}, true);  // WOULD_BLOCK
  (void)r.Publish(1, 32, Bytes{0x01}, true);  // WOULD_BLOCK again: the flag is one
  (void)r.Tx();
  (void)r.Rx("201001");
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 1U);
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Tx();
  (void)r.Rx("201002");
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 1U);
}

TEST(Send, BestEffortMessagesUseTheirOwnSeqsAndFreeTheirSlotWithTheLastPacket) {
  ResetApp();
  Rig r;
  r.Open();
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, false), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x02}, false), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x03}, false), TPP_LINK_E_WOULD_BLOCK);  // both transmit slots are held
  EXPECT_EQ(r.Tx(), "1010002001");                                          // the oldest first
  EXPECT_EQ(r.Tx(), "1010012002");
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 1U);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x03}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210002003");
}

TEST(Send, AMessageThatDoesNotFitIsCutIntoFragments) {
  ResetApp();
  Rig r;
  r.Open();
  EXPECT_EQ(r.Publish(1, 32, Twenty(), true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(),
            "13100000"
            "14"
            "20"
            "000102030405060708090A0B0C0D");
  EXPECT_EQ(r.Tx(),
            "1310000E"
            "0E0F10111213");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_E_WOULD_BLOCK);
  (void)r.Rx("201000");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, 0U);
}

TEST(Send, TheWindowHoldsBackFragmentsUntilAProgressAck) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  c.peer_frag_window = 1;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  EXPECT_EQ(r.Tx(),
            "13100000"
            "14"
            "20"
            "000102030405060708090A0B0C0D");
  EXPECT_EQ(r.Tx(), "-");  // W = 1: one fragment outstanding
  (void)r.Rx("2110000E");  // progress ACK, offset 14
  EXPECT_EQ(r.Tx(),
            "1310000E"
            "0E0F10111213");
  EXPECT_EQ(r.Tx(), "-");
  (void)r.Rx("201000");
  EXPECT_EQ(r.results.size(), 1U);
}

TEST(Send, AFinalAckEndsTheMessageEvenBeforeTheLastFragmentWasTaken) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  c.peer_frag_window = 1;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  (void)r.Tx();
  (void)r.Rx("201000");
  EXPECT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
}

}  // namespace
}  // namespace tpp_test
