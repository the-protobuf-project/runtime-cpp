// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/first_packet_test.cc A final ACK before the first packet of a
 * REQUEST, a REPLY or a CANCEL was taken matches nothing (spec.md section 6.3): the
 * message is still sent, and its own ACK completes it. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

TEST(FirstPacket, ARequestIsNotCompletedByAnAckBeforeItsFirstPacket) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_TRUE(r.log.empty());
  EXPECT_EQ(r.Tx(), "122100210100882708D00F") << "the REQUEST is still sent";
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_EQ(r.Rx("12220001000008D00F"), TPP_LINK_OK);
  EXPECT_EQ(r.Logged("result 0 call 1"), 1U);
}

TEST(FirstPacket, AReplyIsNotCompletedByAnAckBeforeItsFirstPacket) {
  CallRig r;
  r.Open();
  ASSERT_EQ(r.Rx("12210021010088"
                 "2708D00F"),
            TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  ASSERT_EQ(r.Reply(1, 0, kBody), TPP_LINK_OK);
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);  // the seq of the REPLY, nothing of it taken
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_EQ(r.Tx(), "12220001000008D00F") << "the REPLY is still sent";
  EXPECT_EQ(r.Rx("12210121010088"
                 "2708D00F"),
            TPP_LINK_OK);  // the entry is held until the REPLY has its ACK: the same call
                           // id is malformed
  EXPECT_EQ(r.Tx(), "202701");
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
}

TEST(FirstPacket, ACancelIsNotCompletedByAnAckBeforeItsFirstPacket) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  (void)r.Tx();
  ASSERT_EQ(r.Rx("202000"),
            TPP_LINK_OK);  // the REQUEST is acknowledged: the call waits for its REPLY
  ASSERT_EQ(
      r.Cancel(id),
      TPP_LINK_OK);  // the CANCEL takes the position of the channel at once, with seq 1
  r.log.clear();
  EXPECT_EQ(r.Rx("202001"), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  EXPECT_EQ(r.Tx(), "1223010100") << "the CANCEL is still sent";
  EXPECT_EQ(r.Rx("202001"), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
}

}  // namespace
}  // namespace tpp_test
