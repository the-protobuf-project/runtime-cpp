// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/loss_test.cc Calls and the loss of the session (spec.md
 * sections 7.4, 7.6 and 8.7): UNAVAILABLE for what the application can see, silence for
 * the rest, no event of its own for a served call, and the numbering of the next session.
 * @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

TEST(CallsLost, EveryVisibleCallEndsUnavailableBeforeTheLostEvent) {
  CallRig r;
  r.Open();
  std::uint32_t a = 0, b = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &a), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &b), TPP_LINK_OK);
  (void)r.Tx();
  (void)r.Tx();
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);  // call b is Waiting, call a Issued
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  ASSERT_EQ(r.log.size(), 3U);
  EXPECT_EQ(r.Logged("result 14"), 2U);
  EXPECT_EQ(r.log[2], "event 2 4");
  EXPECT_EQ(r.Cancel(a), TPP_LINK_E_NOT_FOUND);
}

TEST(CallsLost, ACallInRepliedOrCancellingIsFreedSilently) {
  CallRig r;
  r.Open();
  std::uint32_t a = 0, b = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &a), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &b), TPP_LINK_OK);
  (void)r.Tx();
  (void)r.Tx();
  EXPECT_EQ(r.Rx("12120001000008D00F"), TPP_LINK_OK);  // call a: Replied
  EXPECT_EQ(r.Cancel(b), TPP_LINK_OK);                 // call b: Cancelling
  r.log.clear();
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"event 2 4"});
}

TEST(CallsLost, AServedCallIsFreedWithNoEventOfItsOwn) {
  CallRig r;
  r.Open();
  EXPECT_EQ(r.Rx("121100210100882708D00F"), TPP_LINK_OK);  // call 1, Handling
  EXPECT_EQ(r.Rx("122100210200882708D00F"), TPP_LINK_OK);  // call 2 on channel 2
  EXPECT_EQ(r.Reply(2, 0, kBody), TPP_LINK_OK);            // Replying
  r.log.clear();
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"event 2 4"});
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(r.Reply(2, 0, kBody), TPP_LINK_E_NOT_FOUND);
}

TEST(CallsLost, ACallbackCannotIssueACallWhileTheTableIsBeingFailed) {
  CallRig r;
  r.Open();
  std::uint32_t a = 0, b = 0, c = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &a), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &b), TPP_LINK_OK);
  std::int32_t inside = 99;
  r.in_result = [&](CallRig& g, const tpp_link_result&) {
    inside = g.Call(3, 33, 5000, kBody, &c);
  };
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(inside, TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(r.Logged("result 14"), 2U);
}

// An acknowledged publish on channel 3 whose result goes to *results.
std::int32_t PublishAcked(CallRig& r, int* results) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 3;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  a.user = results;
  a.on_result = [](void* u, const tpp_link_result*) { ++*static_cast<int*>(u); };
  return tpp_link_publish(r.l(), &a, r.now);
}

// What a callback of a session loss tries: a call, an acknowledged publish and a PING.
// None may be accepted: the session is over, and what was accepted would be wiped by the
// clearing of the tables (a call left ISSUED for 60 s, a publish whose result never
// comes).
struct Attempts {
  std::int32_t call = 99, publish = 99, ping = 99;
  std::uint32_t state = 99;
  int publish_results = 0;
};

/// From inside the result callback of the lost call, tries a call, a publish and a
/// stream, keeping what each answered.
void TryFromACallback(CallRig& r, Attempts* t) {
  r.in_result = [&r, t](CallRig&, const tpp_link_result&) {
    std::uint32_t id = 0;
    t->call = r.Call(3, 33, 5000, kBody, &id);
    t->publish = PublishAcked(r, &t->publish_results);
    t->ping = tpp_link_ping(r.l(), nullptr, nullptr, r.now);
    t->state = tpp_link_get_state(r.l());
  };
}

/// Every attempt made after the loss was refused with NotOpen, and the link is in
/// state_after_loss.
void ExpectNothingWasAccepted(CallRig& r, const Attempts& t,
                              std::uint32_t state_after_loss) {
  EXPECT_EQ(t.call, TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(t.publish, TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(t.ping, TPP_LINK_E_NOT_OPEN);
  EXPECT_NE(t.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN))
      << "the state has left OPEN when the first completion runs";
  EXPECT_EQ(t.publish_results, 0);
  const std::size_t n = r.log.size();
  r.At(r.now + 70000);  // a call accepted by mistake would end DEADLINE_EXCEEDED here
  EXPECT_EQ(r.Logged("result 4"), 0U);
  EXPECT_EQ(r.log.size(), n);
  EXPECT_EQ(tpp_link_get_state(r.l()), state_after_loss);
}

TEST(CallsLost, SendsFromTheCompletionsOfATransportDownAnswerNotOpen) {
  CallRig r;
  r.Open();
  std::uint32_t a = 0;
  int results = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &a), TPP_LINK_OK);
  EXPECT_EQ(PublishAcked(r, &results), TPP_LINK_OK);
  Attempts t;
  TryFromACallback(r, &t);
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(results, 1) << "the publish was failed once, from the loss";
  EXPECT_EQ(r.log.back(), "event 2 4")
      << "completions first, then SESSION_LOST (spec.md section 8.7)";
  ExpectNothingWasAccepted(r, t, TPP_LINK_STATE_CLOSED);
}

TEST(CallsLost, SendsFromTheCompletionsOfAPeerCloseAnswerNotOpen) {
  CallRig r;
  r.Open();
  std::uint32_t a = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &a), TPP_LINK_OK);
  Attempts t;
  TryFromACallback(r, &t);
  EXPECT_EQ(r.Rx("10020000"), TPP_LINK_OK);  // CLOSE from the peer: the transport stays
                                             // up, the next state is HELLO
  EXPECT_EQ(r.Logged("result 14"), 1U);
  EXPECT_EQ(r.log.back(), "event 2 2");
  ExpectNothingWasAccepted(r, t, TPP_LINK_STATE_HELLO);
}

TEST(CallsLost, TheNextSessionNumbersFromOneAgain) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 2U);
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  r.Open();
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 1U);
  EXPECT_EQ(r.Tx(), "121100210100882708D00F")
      << "a REQUEST is never sent again in a new session: this one is new, with seq 0";
}

}  // namespace
}  // namespace tpp_test
