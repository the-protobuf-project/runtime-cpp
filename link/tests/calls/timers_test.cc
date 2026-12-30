// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/timers_test.cc Every entry point that takes now_ms first runs
 * the timers that are due at that now_ms (spec.md section 1), and a BUSY final ACK
 * settles the REQUEST of a call that already ended (spec.md section 7.4) when it is
 * processed. The clock of the rig moves without a tick, so that only the entry point
 * under test can have run the timers. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

// A publish with an acknowledgement on channel 1, id 32, no payload.
std::int32_t PublishAcked(CallRig& r) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  return tpp_link_publish(r.l(), &a, r.now);
}

TEST(EntryTimers, ACancelAtTheDeadlineFindsTheCallAlreadyCompleted) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(
      r.Call(2, 33, 100, kBody, &id),
      TPP_LINK_OK);  // the REQUEST is never taken: it is dropped when the deadline passes
  r.now = 1100;
  EXPECT_EQ(r.Cancel(id), TPP_LINK_E_NOT_FOUND)
      << "the deadline ran first and freed the entry";
  EXPECT_EQ(r.log, std::vector<std::string>{"result 4 call 1"});
  EXPECT_COUNT(r, calls_expired, 1U);
  EXPECT_EQ(r.Tx(), "-");
}

TEST(EntryTimers, ACallAtTheDeadlineOfAnotherFindsItsEntryFree) {
  CallRig r(1);
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 100, kBody, &id), TPP_LINK_OK);
  r.now = 1100;
  EXPECT_EQ(r.Call(3, 33, 100, kBody, &id), TPP_LINK_OK)
      << "the table had one entry, and the first call has expired";
  EXPECT_EQ(id, 2U);
  EXPECT_EQ(r.log, std::vector<std::string>{"result 4 call 1"});
}

TEST(EntryTimers, AReplyAtTheDeadlineOfTheCallIsRefused) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Rx("1221002101006408D00F"),
            TPP_LINK_OK);  // REQUEST, call 1, deadline 100 ms from delivery
  EXPECT_EQ(r.log, std::vector<std::string>{"request 1"});
  r.now = 1100;
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND)
      << "the entry was freed by the deadline before the reply was looked at";
  EXPECT_EQ(r.Logged("event"), 1U) << "CALL_EXPIRED";
}

TEST(EntryTimers, APublishAtTheLastRetransmissionFindsTheSessionLost) {
  CallRig r;  // both sides RELIABLE: 2000 ms, then 4000 ms, then 8000 ms, and the session
              // is lost at the third expiry
  r.Open();
  EXPECT_EQ(PublishAcked(r), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-");
  r.At(3000);
  EXPECT_NE(r.Tx(), "-");
  r.At(7000);
  EXPECT_NE(r.Tx(), "-");
  r.log.clear();
  r.now = 15000;
  EXPECT_EQ(PublishAcked(r), TPP_LINK_E_NOT_OPEN)
      << "the timers ran first: retries used up, the session is lost";
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.Logged("event"), 1U) << "the loss was reported (EV_LOST)";
}

TEST(EntryTimers, ACancelInsideACallbackRunsNoTimers) {
  CallRig r;
  r.Open();
  std::uint32_t first = 0, second = 0;
  EXPECT_EQ(r.Call(2, 33, 100, kBody, &first), TPP_LINK_OK);
  EXPECT_EQ(r.Call(3, 33, 5000, kBody, &second), TPP_LINK_OK);
  std::int32_t inside = 99;
  r.in_result = [&](CallRig& g, const tpp_link_result&) { inside = g.Cancel(second); };
  r.now = 1100;
  EXPECT_EQ(r.Cancel(77), TPP_LINK_E_NOT_FOUND)
      << "this entry runs the timers: the first call completes, its callback cancels the "
         "second";
  EXPECT_EQ(inside, TPP_LINK_OK);
  const std::vector<std::string> want = {"result 4 call 1", "result 1 call 2"};
  EXPECT_EQ(r.log, want);
}

// The REQUEST of a call that ended is in BusyWait after the BUSY: it is dropped, the
// entry freed and CAN_SEND raised at once.
void ExpectSettledByTheBusyAck(CallRig& r) {
  r.log.clear();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_E_WOULD_BLOCK)
      << "channel 2 is held; this sets the CAN_SEND flag";
  EXPECT_EQ(r.Rx("202100"), TPP_LINK_OK);  // final ACK BUSY, seq 0
  EXPECT_EQ(r.log, std::vector<std::string>{"event 3 0"})
      << "freed when the BUSY was processed, not at the next timers run";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE)
      << "no BUSY resend timer, nothing to settle later";
  EXPECT_EQ(r.Tx(), "-") << "the REQUEST is not sent again and no CANCEL goes";
}

TEST(BusyAck, AnEndedCallByCancelFreesTheRequestWhenTheBusyIsProcessed) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-");  // the REQUEST is in flight
  EXPECT_EQ(r.Cancel(id), TPP_LINK_OK);
  ExpectSettledByTheBusyAck(r);
}

TEST(BusyAck, ARepliedCallFreesTheRequestWhenTheBusyIsProcessed) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-");
  EXPECT_EQ(r.Rx("12220001000008D00F"),
            TPP_LINK_OK);  // the REPLY crossed the REQUEST's ACK
  EXPECT_EQ(r.Logged("result 0 call 1"), 1U);
  EXPECT_EQ(r.Tx(), "202000");
  ExpectSettledByTheBusyAck(r);
}

TEST(BusyAck, ALiveCallKeepsItsRequestForTheResend) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-");
  EXPECT_EQ(r.Rx("202100"), TPP_LINK_OK);
  EXPECT_NE(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE) << "the BUSY timer runs";
  r.At(1100);
  EXPECT_NE(r.Tx(), "-") << "sent again as a new message after 100 ms";
}

}  // namespace
}  // namespace tpp_test
