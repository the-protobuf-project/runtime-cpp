// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/callee_test.cc The callee side of calls (spec.md sections 5.4
 * step 8, 7.3, 7.4, 7.6 and 14.5): delivery, the answer to a REQUEST, reply, CANCEL, the
 * deadline and the local results of reply. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

// A REQUEST on channel 2, method 33, deadline 5000 ms, payload 08D00F, with seq 0..9 and
// call id 1..9.
std::string Request(std::uint32_t seq, std::uint32_t call) {
  return std::string("12210") + static_cast<char>('0' + seq) + "210" +
         static_cast<char>('0' + call) + "00882708D00F";
}

TEST(Callee, ARequestIsDeliveredOnceAnsweredAndRepliedFromItsSlot) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"request 1"});
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK)
      << "a copy (d = 255) is answered again and never delivered";
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.log.size(), 1U);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "12220001000008D00F");
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND) << "already answered";
  r.At(3000);  // 2000 ms without an ACK: the same bytes again, the handler does not run
               // again
  EXPECT_EQ(r.Tx(), "12220001000008D00F");
  EXPECT_EQ(r.log.size(), 1U);
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Request(1, 1)), TPP_LINK_OK)
      << "the entry was freed by the final ACK of the REPLY: the id is usable again";
  EXPECT_EQ(r.log.size(), 2U);
}

TEST(Callee, AResultAfterAnAcceptedReplyIsIgnoredAndCounted) {
  CallRig r;
  r.Open();
  r.request_result = TPP_LINK_E_BUSY;
  std::int32_t inside = 99;
  r.in_request = [&](CallRig& g, const tpp_link_request& q) {
    inside = g.Reply(q.call_id, 0, kBody);
  };
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(inside, TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000") << "the final status is OK";
  EXPECT_EQ(r.Tx(), "12220001000008D00F");
  EXPECT_COUNT(r, handler_bad_result, 1U);
  EXPECT_COUNT(r, refused_busy, 0U);
  EXPECT_COUNT(r, refused_malformed, 0U);
}

TEST(Callee, ARefusedRequestFreesItsEntry) {
  CallRig r(1);
  r.Open();
  r.request_result = TPP_LINK_E_BUSY;
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202100");
  EXPECT_COUNT(r, refused_busy, 1U);
  r.request_result = TPP_LINK_OK;
  EXPECT_EQ(r.Rx(Request(1, 1)), TPP_LINK_OK) << "sent again as a new message";
  EXPECT_EQ(r.Tx(), "202001");
  EXPECT_EQ(r.log.size(), 2U);
}

TEST(Callee, ADuplicateCallIdIsMalformedAndAFullTableIsBusy) {
  CallRig r(1);
  r.Open();
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.Rx(Request(1, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202701");
  EXPECT_EQ(r.Rx(Request(2, 2)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202102");
  EXPECT_COUNT(r, refused_malformed, 1U);
  EXPECT_COUNT(r, refused_busy, 1U);
  EXPECT_EQ(r.log.size(), 1U) << "neither reached the handler";
}

TEST(Callee, ACancelTellsTheHandlerOnlyWhileTheCallIsBeingHandled) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.Rx("1223010100"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202001");
  const std::vector<std::string> want = {"request 1", "event 9 1"};
  EXPECT_EQ(r.log, want);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(r.Rx(Request(2, 2)), TPP_LINK_OK);
  EXPECT_EQ(r.Reply(2, 0, kBody), TPP_LINK_OK);
  (void)r.Tx();  // the final ACK of the REQUEST
  (void)r.Tx();  // the REPLY
  EXPECT_EQ(r.Rx("1223030200"), TPP_LINK_OK) << "Replying: no effect";
  EXPECT_EQ(r.Tx(), "202003");
  EXPECT_EQ(r.Logged("event 9"), 1U);
  EXPECT_EQ(r.Rx("1223040900"), TPP_LINK_OK) << "unknown call";
  EXPECT_EQ(r.Tx(), "202004");
}

TEST(Callee, TheDeadlineStartsAtDeliveryAndFreesTheEntry) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  r.At(5999);
  EXPECT_EQ(r.log.size(), 1U);
  r.At(6000);
  const std::vector<std::string> want = {"request 1", "event 10 1"};
  EXPECT_EQ(r.log, want);
  EXPECT_COUNT(r, calls_expired, 1U);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND);
}

TEST(Callee, TheLocalResultsOfReply) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND) << "no such call";
  EXPECT_EQ(r.Rx(Request(0, 1)), TPP_LINK_OK);
  (void)r.Tx();
  EXPECT_EQ(r.Reply(1, 0, Bytes(257, 1)), TPP_LINK_E_TOO_LARGE)
      << "the peer's max_message is 256";
  tpp_link_publish_args pub = {};
  pub.struct_size = sizeof(pub);
  pub.abi_version = TPP_LINK_ABI_VERSION;
  pub.channel = 2;
  pub.id = 32;
  pub.flags = TPP_LINK_PUB_ACK;
  EXPECT_EQ(tpp_link_publish(r.l(), &pub, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_WOULD_BLOCK)
      << "an acknowledged message of the channel is in flight";
  EXPECT_COUNT(r, would_block, 1U);
  EXPECT_EQ(r.Tx(), "12200020");  // the publish: control, channel and kind, seq 0, id 32
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  EXPECT_EQ(r.log.back(), "event 3 0");
  EXPECT_EQ(r.Reply(1, 5, Bytes{1, 2}), TPP_LINK_OK) << "an error status with detail";
  EXPECT_EQ(r.Tx(), "1222010100050102");  // seq 1: the publish had seq 0
}

}  // namespace
}  // namespace tpp_test
