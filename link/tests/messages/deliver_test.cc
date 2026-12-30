// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/messages/deliver_test.cc The delivery of messages (spec.md
 * sections 5.4 step 8, 7.3 and 3.6): on_message, the final ACK status that its result
 * gives, the counters HANDLER_BAD_RESULT and REFUSED_*, the id check, REPLY and CANCEL,
 * and what a callback may call. The tests of the id check, REPLY and CANCEL, and what a
 * callback may call are in deliver_ids_test.cc. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/messages/rig.h"

namespace tpp_test {
namespace {

// The ACK the link answers for channel 1 with status s and seq.
std::string Ack(std::uint32_t status, std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "201";
  s += d[status & 15U];
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s;
}

// An acknowledged publish on channel 1 with id 32 and payload 01.
std::string Acked(std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "1210";
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s + "2001";
}

TEST(Deliver, ABestEffortPublishReachesOnMessageAndGetsNoAck) {
  MsgRig r;
  r.Open();
  EXPECT_EQ(r.Rx("1010002001"), TPP_LINK_OK);
  ASSERT_EQ(r.got.size(), 1U);
  EXPECT_EQ(r.got[0].channel, 1U);
  EXPECT_EQ(r.got[0].id, 32U);
  EXPECT_EQ(r.got[0].ack, 0U);
  EXPECT_EQ(r.got[0].payload, Bytes{1});
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Deliver, AnAcknowledgedPublishIsAnsweredOkAfterTheHandlerReturned) {
  MsgRig r;
  r.Open();
  EXPECT_EQ(r.Rx("1220002101"), TPP_LINK_OK);  // channel 2, id 33
  ASSERT_EQ(r.got.size(), 1U);
  EXPECT_EQ(r.got[0].channel, 2U);
  EXPECT_EQ(r.got[0].id, 33U);
  EXPECT_EQ(r.got[0].ack, 1U);
  EXPECT_EQ(r.Tx(), "202000");
}

TEST(Deliver, AFragmentedPublishIsDeliveredWhole) {
  MsgRig r;
  r.Open();
  EXPECT_EQ(r.Rx("13100000"
                 "14"
                 "20"
                 "000102030405060708090A0B0C0D"),
            TPP_LINK_OK);
  EXPECT_TRUE(r.got.empty());
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Rx("1310000E"
                 "0E0F10111213"),
            TPP_LINK_OK);
  ASSERT_EQ(r.got.size(), 1U);
  ASSERT_EQ(r.got[0].payload.size(), 20U);
  EXPECT_EQ(r.got[0].payload[19], 0x13);
  EXPECT_EQ(r.Tx(), "201000");
}

TEST(Deliver, TheResultOfTheHandlerIsTheFinalAckStatus) {
  struct Row {
    std::int32_t result;
    std::uint32_t status;
    std::uint32_t bad;  // HANDLER_BAD_RESULT after this row
  };
  // OK, BUSY, NO_HANDLER, UNKNOWN_ID, UNSUPPORTED and MALFORMED (the C API's
  // INVALID_ARGUMENT) are the results a handler may give (7.3).
  const Row rows[] = {{TPP_LINK_OK, 0, 0},
                      {TPP_LINK_E_BUSY, 1, 0},
                      {TPP_LINK_E_NO_HANDLER, 6, 0},
                      {TPP_LINK_E_UNKNOWN_ID, 3, 0},
                      {TPP_LINK_E_UNSUPPORTED, 4, 0},
                      {TPP_LINK_E_INVALID_ARGUMENT, 7, 0},
                      {TPP_LINK_E_WOULD_BLOCK, 7, 1},
                      {TPP_LINK_E_NOT_OPEN, 7, 2},
                      {TPP_LINK_E_TOO_LARGE, 7, 3},
                      {TPP_LINK_E_NO_CODEC, 7, 4},
                      {TPP_LINK_E_NOT_FOUND, 7, 5},
                      {5, 7, 6},
                      {-100, 7, 7}};
  MsgRig r;
  r.Open();
  std::uint32_t seq = 0;
  for (const Row& row : rows) {
    r.handler_result = row.result;
    EXPECT_EQ(r.Rx(Acked(seq)), TPP_LINK_OK);
    EXPECT_EQ(r.Tx(), Ack(row.status, seq)) << "handler result " << row.result;
    EXPECT_COUNT(r, handler_bad_result, row.bad) << "handler result " << row.result;
    ++seq;
  }
  EXPECT_EQ(r.got.size(), 13U);
  EXPECT_COUNT(r, refused_busy, 1U);
  EXPECT_COUNT(r, refused_no_handler, 1U);
  EXPECT_COUNT(r, refused_unknown_id, 1U);
  EXPECT_COUNT(r, refused_unsupported, 1U);
  EXPECT_COUNT(r, refused_malformed, 8U)
      << "the MALFORMED of the handler and the 7 results Link cannot use";
}

TEST(Deliver, ARefusedBestEffortPublishIsCountedAndNotAnswered) {
  MsgRig r;
  r.Open();
  r.handler_result = TPP_LINK_E_BUSY;
  EXPECT_EQ(r.Rx("1010002001"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, refused_busy, 1U);
  r.handler_result = -100;
  EXPECT_EQ(r.Rx("1010012001"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, handler_bad_result, 1U);
  EXPECT_COUNT(r, refused_malformed, 1U);
}

TEST(Deliver, NoOnMessageCallbackIsNoHandler) {
  Opts o;
  o.handler = false;
  MsgRig r(o);
  r.Open();
  EXPECT_EQ(r.Rx(Acked(0)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), Ack(6, 0));
  EXPECT_EQ(r.Rx("1010012001"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, refused_no_handler, 2U) << "counted whether or not an ACK is sent";
  EXPECT_COUNT(r, handler_bad_result, 0U);
}

}  // namespace
}  // namespace tpp_test
