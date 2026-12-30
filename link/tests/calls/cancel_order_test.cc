// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/cancel_order_test.cc A call that needs a CANCEL (spec.md
 * section 7.4): the CANCEL is queued, and takes or reserves the channel position, before
 * the completion is reported. So an acknowledged publish or a call on that channel made
 * inside the CANCELLED or DEADLINE_EXCEEDED completion callback answers WOULD_BLOCK, for
 * a cancel() and for a deadline, whether the REQUEST is still in flight or has its final
 * ACK; a call that needs no CANCEL (its REQUEST was never sent) frees the position first,
 * and another channel is never touched. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

// What a completion callback of the call tried, on the channel of the call (2) and on
// channel 3.
struct Tries {
  std::int32_t publish2 = 99, call2 = 99, publish3 = 99;
  int seen = 0;
};

// An acknowledged publish on channel, id 32, no payload.
std::int32_t PublishAcked(CallRig& r, std::uint32_t channel) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = channel;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  return tpp_link_publish(r.l(), &a, r.now);
}

// The completion of the call (status) tries a publish and a call on channel 2 and a
// publish on channel 3, once.
void Spy(CallRig& r, Tries* t, std::uint32_t status) {
  r.in_result = [t, status](CallRig& g, const tpp_link_result& res) {
    if (res.status != status || t->seen++ != 0) {
      return;
    }
    std::uint32_t id = 0;
    t->publish2 = PublishAcked(g, 2);
    t->call2 = g.Call(2, 33, 5000, kBody, &id);
    t->publish3 = PublishAcked(g, 3);
  };
}

// Call 1 on channel 2 with the deadline in ms; its REQUEST is taken, and with final ACK
// OK when acked.
void CallOnChannel2(CallRig& r, std::uint32_t deadline_ms, bool acked) {
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, deadline_ms, kBody, &id), TPP_LINK_OK);
  ASSERT_EQ(id, 1U);
  ASSERT_NE(r.Tx(), "-");
  if (acked) {
    ASSERT_EQ(r.Rx("202000"), TPP_LINK_OK);
  }
}

/// The CANCEL kept its place: a publish on channel 2 waited behind it.
void ExpectReserved(const Tries& t) {
  EXPECT_EQ(t.seen, 1);
  EXPECT_EQ(t.publish2, TPP_LINK_E_WOULD_BLOCK)
      << "the CANCEL holds the position of channel 2 when the completion runs";
  EXPECT_EQ(t.call2, TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(t.publish3, TPP_LINK_OK) << "another channel is free";
}

TEST(CancelOrder, CancelOfACallWithItsFinalAckHasTheCancelQueuedBeforeCancelled) {
  CallRig r;
  r.Open();
  CallOnChannel2(r, 5000, true);
  Tries t;
  Spy(r, &t, TPP_LINK_STATUS_CANCELLED);
  EXPECT_EQ(r.Cancel(1), TPP_LINK_OK);
  ExpectReserved(t);
  EXPECT_EQ(r.Tx(), "1223010100")
      << "the CANCEL of call 1 is the next packet of channel 2, seq 1";
}

TEST(CancelOrder, CancelOfACallWhoseRequestIsStillInFlightReservesTheChannel) {
  CallRig r;
  r.Open();
  CallOnChannel2(r, 5000, false);
  Tries t;
  Spy(r, &t, TPP_LINK_STATUS_CANCELLED);
  EXPECT_EQ(r.Cancel(1), TPP_LINK_OK);
  ExpectReserved(t);
}

TEST(CancelOrder,
     DeadlineOfACallWithItsFinalAckHasTheCancelQueuedBeforeDeadlineExceeded) {
  CallRig r;
  r.Open();
  CallOnChannel2(r, 50, true);
  Tries t;
  Spy(r, &t, TPP_LINK_STATUS_DEADLINE_EXCEEDED);
  r.At(r.now + 50);
  ExpectReserved(t);
  EXPECT_EQ(r.Tx(), "1223010100")
      << "the CANCEL of call 1 is the next packet of channel 2, seq 1";
}

TEST(CancelOrder, DeadlineOfACallWhoseRequestIsStillInFlightReservesTheChannel) {
  CallRig r;
  r.Open();
  CallOnChannel2(r, 50, false);
  Tries t;
  Spy(r, &t, TPP_LINK_STATUS_DEADLINE_EXCEEDED);
  r.At(r.now + 50);
  ExpectReserved(t);
}

TEST(CancelOrder, ACallThatNeedsNoCancelFreesTheChannelBeforeTheCompletion) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 5000, kBody, &id),
            TPP_LINK_OK);  // the REQUEST is queued and never taken
  Tries t;
  Spy(r, &t, TPP_LINK_STATUS_CANCELLED);
  EXPECT_EQ(r.Cancel(id), TPP_LINK_OK);
  EXPECT_EQ(t.seen, 1);
  EXPECT_EQ(t.publish2, TPP_LINK_OK) << "no CANCEL is owed: the position is free";
}

}  // namespace
}  // namespace tpp_test
