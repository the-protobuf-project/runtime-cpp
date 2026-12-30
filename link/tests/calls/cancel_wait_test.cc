// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/cancel_wait_test.cc A CANCEL that waits for the in-flight
 * position of its channel goes as soon as the position is free (spec.md section 7.4),
 * whatever freed it: a final ACK, or a message that was dropped (a call that expired or
 * was cancelled while its REQUEST waited for a BUSY resend, or was queued again after a
 * BUSY and settled by the next BUSY). Reproduction of the soak finding: the CANCEL was
 * never sent and the channel blocked for ever. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

// An acknowledged publish on channel 2, id 32, no payload.
std::int32_t PublishAcked(CallRig& r) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 2;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  return tpp_link_publish(r.l(), &a, r.now);
}

// Call X (call 1, deadline 50 ms) is delivered and never answered: its REQUEST has the
// final ACK OK, so it is Waiting.
void WaitingCallX(CallRig& r) {
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 50, kBody, &id), TPP_LINK_OK);
  ASSERT_EQ(id, 1U);
  ASSERT_NE(r.Tx(), "-");
  ASSERT_EQ(r.Rx("202000"), TPP_LINK_OK);  // final ACK OK, seq 0
}

// The CANCEL of call 1 is the next unit; its ACK frees the channel for the application
// again.
void ExpectCancelOfXThenAFreeChannel(CallRig& r, const char* ack) {
  const std::string cancel = r.Tx();
  EXPECT_NE(cancel, "-")
      << "the CANCEL of call 1 takes the position as soon as it is free";
  EXPECT_NE(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE)
      << "its retransmission timer runs";
  EXPECT_EQ(PublishAcked(r), TPP_LINK_E_WOULD_BLOCK) << "the CANCEL holds the position";
  EXPECT_EQ(r.Rx(ack), TPP_LINK_OK);
  EXPECT_EQ(r.Logged("event 3 0"), 1U) << "CAN_SEND once the CANCEL is acknowledged";
  EXPECT_EQ(PublishAcked(r), TPP_LINK_OK) << "the channel is not blocked";
}

TEST(CancelWaits, TheNextCallDroppedWhileItWaitsForABusyResendReleasesTheCancel) {
  CallRig r;
  r.Open();
  WaitingCallX(r);
  std::uint32_t y = 0;
  ASSERT_EQ(r.Call(2, 33, 80, kBody, &y),
            TPP_LINK_OK);  // Y waits for the position of the channel as the next message
  ASSERT_NE(r.Tx(), "-");
  ASSERT_EQ(r.Rx("202101"), TPP_LINK_OK);  // BUSY, seq 1: Y is in BusyWait until 1100
  r.At(1050);                              // X expires: its CANCEL has to wait for Y
  EXPECT_EQ(r.Logged("result 4 call 1"), 1U);
  EXPECT_EQ(r.Tx(), "-");
  r.At(1080);  // Y expires inside the wait and is dropped, which frees the position
  EXPECT_EQ(r.Logged("result 4 call 2"), 1U);
  ExpectCancelOfXThenAFreeChannel(r, "202002");
}

TEST(CancelWaits, ACallEndedByCancelWhileWaitingForABusyResendReleasesTheCancel) {
  CallRig r;
  r.Open();
  WaitingCallX(r);
  std::uint32_t y = 0;
  ASSERT_EQ(r.Call(2, 33, 5000, kBody, &y), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  ASSERT_EQ(r.Rx("202101"), TPP_LINK_OK);
  r.At(1050);
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Cancel(y),
            TPP_LINK_OK);  // the application cancels Y: dropped without a CANCEL
  EXPECT_EQ(r.Logged("result 1 call 2"), 1U);
  ExpectCancelOfXThenAFreeChannel(r, "202002");
}

TEST(CancelWaits, ARequestSettledByTheBusyAckReleasesTheCancel) {
  CallRig r;
  r.Open();
  WaitingCallX(r);
  std::uint32_t y = 0;
  ASSERT_EQ(r.Call(2, 33, 80, kBody, &y), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");  // Y's REQUEST is in flight
  r.At(1050);              // X expires: its CANCEL waits
  r.At(1080);  // Y expires with its REQUEST in flight: Cancelling, nothing to drop yet
  EXPECT_EQ(r.Tx(), "-");
  ASSERT_EQ(r.Rx("202101"), TPP_LINK_OK);  // BUSY: Y's REQUEST is dropped instead of sent
                                           // again, which frees the position
  ExpectCancelOfXThenAFreeChannel(r, "202002");
}

}  // namespace
}  // namespace tpp_test
