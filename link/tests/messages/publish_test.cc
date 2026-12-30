// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/messages/publish_test.cc The sending of publishes (spec.md
 * sections 6.7, 7.5 and 8.7): the local results and their order, the bytes on the wire,
 * the result of an acknowledged publish for every final ACK status, CAN_SEND and the loss
 * of the session. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/messages/rig.h"
#include "tpp/link/core/state.h"

namespace tpp_test {
namespace {

// A final ACK for channel 1: status s (0..15) and seq.
std::string Ack(std::uint32_t status, std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "201";
  s += d[status & 15U];
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s;
}

/// The arguments of a publish of payload, with this message id, channel and flags.
tpp_link_publish_args Args(const Bytes& payload, std::uint32_t id = 32,
                           std::uint32_t channel = 1, std::uint32_t flags = 0) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = payload.data();
  a.payload_len = static_cast<std::uint32_t>(payload.size());
  a.channel = channel;
  a.id = id;
  a.flags = flags;
  return a;
}

TEST(Publish, InvalidArgumentsComeBeforeEveryOtherResult) {
  MsgRig r;  // CLOSED: not open as well, but the arguments are judged first (spec.md 6.7)
  ASSERT_TRUE(r.ok());
  const Bytes none;
  tpp_link_publish_args a = Args(none, 0);
  a.flags = 2;  // an unknown flag
  EXPECT_EQ(tpp_link_publish(r.l(), &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a = Args(none, 0, 0);  // channel 0 is Link's
  EXPECT_EQ(tpp_link_publish(r.l(), &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a = Args(none, 0, 4);  // 4 channels by default: 0..3
  EXPECT_EQ(tpp_link_publish(r.l(), &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a = Args(none, 0);
  a.payload_len = 3;  // a length with no payload
  EXPECT_EQ(tpp_link_publish(r.l(), &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_COUNT(r, would_block, 0U);
}

// A callback may call publish and ping (api.md section 4, rule 5): they are judged like
// any call, here not open.
TEST(Publish, InsideACallbackItIsJudgedLikeAnyOtherCall) {
  MsgRig r;
  ASSERT_TRUE(r.ok());
  r.l()->session.flags |= TPP_LINK_SF_IN_CALLBACK;
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(tpp_link_ping(r.l(), nullptr, nullptr, 0), TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(r.Publish(9, 32, Bytes{1}, true), TPP_LINK_E_INVALID_ARGUMENT);
  r.l()->session.flags = 0;
}

TEST(Publish, NotOpenInEveryStateButOpen) {
  MsgRig r;
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, false), TPP_LINK_E_NOT_OPEN);  // CLOSED
  EXPECT_EQ(tpp_link_transport_up(r.l(), 0x11223344U, 0), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_E_NOT_OPEN);  // HELLO
  (void)r.Tx();
  EXPECT_EQ(r.Rx("0011D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
  (void)r.Tx();
  EXPECT_EQ(r.Rx("0111D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(r.l()),
            static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true),
            TPP_LINK_E_NOT_OPEN);  // application channels need OPEN, also to send
  EXPECT_COUNT(r, would_block, 0U);
}

TEST(Publish, OnlyIdsOfTheAgreedNamesAreUsable) {
  MsgRig r;
  r.Open();  // three names: 32, 33 and 34
  for (std::uint32_t id :
       {0U, 1U, 31U, 35U, 99U, 12287U, 12288U, 16383U, 16384U, 65536U + 32U}) {
    EXPECT_EQ(r.Publish(1, id, Bytes{1}, false), TPP_LINK_E_UNKNOWN_ID) << "id " << id;
  }
  EXPECT_EQ(r.Publish(1, 34, Bytes{1}, false), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1010002201");
}

TEST(Publish, TooLargeAboveTheSmallerOfPeerMaxMessageAndOwnSlot) {
  MsgRig r;
  r.Open();  // the peer's max_message is 256, own 1024
  EXPECT_EQ(r.Publish(1, 32, Bytes(257, 7), true), TPP_LINK_E_TOO_LARGE);
  EXPECT_EQ(r.Publish(1, 32, Bytes(70000, 7), true), TPP_LINK_E_TOO_LARGE);
  EXPECT_EQ(r.Publish(1, 32, Bytes(256, 7), true), TPP_LINK_OK);
  Opts small;
  small.max_message = 100;  // own transmit slot smaller than the peer's limit
  MsgRig s(small);
  s.Open();
  EXPECT_EQ(s.Publish(1, 32, Bytes(101, 7), false), TPP_LINK_E_TOO_LARGE);
  EXPECT_EQ(s.Publish(1, 32, Bytes(100, 7), false), TPP_LINK_OK);
}

TEST(Publish, NoCodecRejectsOnlyAMessageWithPayload) {
  Opts o;
  o.codecs = {TPP_LINK_CODEC_FLATBUFFERS};  // the peer offers protobuf only
  MsgRig r(o);
  r.Open();
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN))
      << "the session still opens";
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_E_NO_CODEC);
  EXPECT_EQ(r.Publish(1, 32, Bytes{}, true), TPP_LINK_OK) << "an empty payload is exempt";
  EXPECT_EQ(r.Tx(),
            "121000"
            "20");
}

TEST(Publish, TheOrderOfTheLocalResults) {
  Opts o;
  o.codecs = {TPP_LINK_CODEC_FLATBUFFERS};
  MsgRig r(o);
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{}, true),
            TPP_LINK_OK);  // the channel now has a message in flight
  EXPECT_EQ(r.Publish(1, 99, Bytes(300, 1), true),
            TPP_LINK_E_UNKNOWN_ID);  // before TOO_LARGE
  EXPECT_EQ(r.Publish(1, 32, Bytes(300, 1), true),
            TPP_LINK_E_TOO_LARGE);                                   // before NO_CODEC
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_E_NO_CODEC);  // before WOULD_BLOCK
  EXPECT_EQ(r.Publish(1, 32, Bytes{}, true), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_COUNT(r, would_block, 1U) << "only the last one counts";
}

TEST(Publish, ARejectedCallSetsNoCanSendFlag) {
  Opts o;
  o.codecs = {TPP_LINK_CODEC_FLATBUFFERS};
  MsgRig r(o);
  r.Open();
  EXPECT_EQ(r.Publish(1, 32, Bytes{}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 99, Bytes{}, true), TPP_LINK_E_UNKNOWN_ID);
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_E_NO_CODEC);
  (void)r.Tx();
  (void)r.Rx(Ack(0, 0));
  EXPECT_EQ(r.log, std::vector<std::string>{"result 0 call 0"})
      << "no CAN_SEND: nothing was refused for lack of room";
}

TEST(Publish, ThePayloadIsCopiedAndSentInTheDocumentedBytes) {
  MsgRig r;
  r.Open();
  Bytes p = {0xAA, 0xBB};
  EXPECT_EQ(r.Publish(2, 33, p, true), TPP_LINK_OK);
  p[0] = 0;  // the application may reuse its buffer
  EXPECT_EQ(r.Tx(), "12200021AABB");
}

TEST(Publish, ABestEffortPublishHasNoResultAndHoldsASlotUntilTaken) {
  MsgRig r;
  r.Open();
  EXPECT_EQ(r.Publish(1, 32, Bytes{1}, false), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{2}, false), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{3}, false),
            TPP_LINK_E_WOULD_BLOCK);  // two transmit slots
  EXPECT_EQ(r.Tx(), "1010002001");
  EXPECT_EQ(r.Tx(), "1010012002");
  EXPECT_EQ(r.log, std::vector<std::string>{"event 3 0"})
      << "CAN_SEND with no argument, and no on_result";
}

}  // namespace
}  // namespace tpp_test
