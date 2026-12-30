// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/forward_jump_calls_test.cc A clock that jumps forward,
 * continued (forward_jump_test.cc): a call that waits for its reply, a stream whose
 * credit is used, and a HELLO that waits for the peer. The deadline of a call is a timer
 * of both sides (spec.md section 7.4): a sleep shorter than it changes nothing, a longer
 * one ends the call at the first entry point after it, once, and the session stays open.
 * Run with --test_output=all to read the table. @ingroup link_tests */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/session/jump_cases.h"
#include "link/tests/support/counters.h"
#include "link/tests/support/features.h"

namespace {

using tpp_test::JumpCase;
using tpp_test::JumpPair;
using tpp_test::kJumpCases;
using tpp_test::Lost;
using tpp_test::Row;

constexpr std::uint32_t kOpen = TPP_LINK_STATE_OPEN;
constexpr std::uint32_t kCallMs = 10000U;      // longer than 5 s and shorter than 60 s
constexpr std::uint32_t kStreamMs = 2000000U;  // 33 minutes: longer than 60 s and shorter
                                               // than 1 h (the field allows 2097151)
const std::uint8_t kItem[1] = {0x08};

// A call with 10 s to run, kept unanswered by b. Under 10 s it stays pending with the
// time that is left, and b's reply completes it; from 10 s up it ends once with
// DEADLINE_EXCEEDED at a and CALL_EXPIRED at b, a late reply of b is refused, and nothing
// is lost.
TEST(ForwardJump, ACallThatWaitsForItsReply) {
  TPP_SKIP_WITHOUT_COUNTERS();
  TPP_SKIP_WITHOUT_CALLS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    ASSERT_TRUE(p.Open());
    std::uint32_t id = 0;
    ASSERT_EQ(p.a.Call(kCallMs, &id), TPP_LINK_OK);
    p.Settle();
    ASSERT_EQ(p.b.held.size(), 1U);
    p.Sleep(c.ms, c.who);
    Row("call", c, p);
    const bool expired = c.ms >= kCallMs;
    EXPECT_EQ(p.a.results,
              expired ? std::vector<std::uint32_t>{TPP_LINK_STATUS_DEADLINE_EXCEEDED}
                      : std::vector<std::uint32_t>{});
    EXPECT_EQ(p.b.Events(TPP_LINK_EV_CALL_EXPIRED), expired ? 1U : 0U);
    if (!expired) {
      EXPECT_EQ(tpp_link_next_deadline(p.a.l()), p.a.now + kCallMs - c.ms)
          << "the time left of the deadline";
    }
    const std::int32_t rc = tpp_link_reply(p.b.l(), p.b.held[0], 0, kItem, 1, p.b.now);
    p.Settle();
    EXPECT_EQ(rc == TPP_LINK_OK, !expired) << "a late reply is refused";
    EXPECT_EQ(p.a.results,
              expired ? std::vector<std::uint32_t>{TPP_LINK_STATUS_DEADLINE_EXCEEDED}
                      : std::vector<std::uint32_t>{0U});
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
    EXPECT_EQ(Lost(p), 0U);
  }
}

// Three calls on three channels with deadlines of 10, 20 and 30 s, all kept by b: one
// sleep of 1 h ends all of them at its first entry point, each once, and every timer of
// both sides that was due has run by then (spec.md section 1: an entry point first runs
// all the timers that are due).
TEST(ForwardJump, SeveralCallsEndAtTheFirstEntryPoint) {
  TPP_SKIP_WITHOUT_COUNTERS();
  TPP_SKIP_WITHOUT_CALLS();
  JumpPair p;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  for (std::uint32_t ch = 1; ch <= 3; ++ch) {
    ASSERT_EQ(p.a.Call(kCallMs * ch, &id, ch), TPP_LINK_OK);
    p.Settle();
  }
  ASSERT_EQ(p.b.held.size(), 3U);
  p.Sleep(3600000, tpp_test::Sleeper::kA);
  const tpp_test::JumpCase c = {3600000, tpp_test::Sleeper::kA};
  Row("calls", c, p);
  EXPECT_EQ(p.a.results,
            std::vector<std::uint32_t>(3, TPP_LINK_STATUS_DEADLINE_EXCEEDED));
  EXPECT_EQ(p.b.Events(TPP_LINK_EV_CALL_EXPIRED), 3U);
  EXPECT_EQ(Lost(p), 0U);
}

// The handshake is half done: side a is ESTABLISHED (it has the HELLO of b), b is still
// in HELLO, and every packet in flight is lost. setup_timeout (10000 ms, spec.md 6.5)
// runs at a: a sleep that passes it loses the session with SETUP_TIMEOUT at the first
// entry point (b had none), and the next handshake opens one; a shorter sleep costs a
// retry.
TEST(ForwardJump, ASetupThatIsLost) {
  TPP_SKIP_WITHOUT_COUNTERS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    (void)tpp_link_transport_up(p.a.l(), 0x11223344U, p.a.now),
        (void)tpp_link_transport_up(p.b.l(), 0xD4C3B2A1U, p.b.now);
    ASSERT_TRUE(JumpPair::Carry(p.a, p.b));  // the HELLO of a, then the HELLO of b
    ASSERT_TRUE(JumpPair::Carry(p.b, p.a));
    while (JumpPair::Drop(p.a) || JumpPair::Drop(p.b)) {}  // the rest is lost
    ASSERT_EQ(tpp_link_get_state(p.a.l()),
              static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
    p.Sleep(c.ms, c.who);
    Row("setup", c, p);
    p.Run(60000);
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
  }
}

// A stream call whose window of 2 is used and not consumed. The credit is a counter, not
// a timer: a sleep under the 33 minutes of the call leaves it as it was, b's consume
// sends the grant, and a sends again. A sleep of 1 h ends the call by its deadline, as
// above.
TEST(ForwardJump, AStreamWithItsCreditUsed) {
  TPP_SKIP_WITHOUT_COUNTERS();
  TPP_SKIP_WITHOUT_STREAMING();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    ASSERT_TRUE(p.Open());
    std::uint32_t id = 0;
    ASSERT_EQ(p.a.Call(kStreamMs, &id), TPP_LINK_OK);
    p.Settle();
    for (int i = 0; i < 2; ++i) {
      ASSERT_EQ(tpp_link_send_item(p.a.l(), id, kItem, 1, p.a.now), TPP_LINK_OK);
      p.Settle();
    }
    ASSERT_EQ(tpp_link_send_item(p.a.l(), id, kItem, 1, p.a.now), TPP_LINK_E_WOULD_BLOCK);
    p.Sleep(c.ms, c.who);
    Row("stream", c, p);
    const bool expired = c.ms >= kStreamMs;
    EXPECT_EQ(p.a.Count(&tpp_link_counters::retransmits) +
                  p.b.Count(&tpp_link_counters::retransmits),
              0U);
    EXPECT_EQ(p.b.Events(TPP_LINK_EV_CALL_EXPIRED), expired ? 1U : 0U);
    const std::int32_t consumed =
        tpp_link_consume(p.b.l(), TPP_LINK_SIDE_CALLEE, id, 2, p.b.now);
    p.Settle();
    const std::int32_t sent = tpp_link_send_item(p.a.l(), id, kItem, 1, p.a.now);
    p.Settle();
    EXPECT_EQ(consumed, expired ? TPP_LINK_E_NOT_FOUND : TPP_LINK_OK);
    EXPECT_EQ(sent, expired ? TPP_LINK_E_NOT_FOUND : TPP_LINK_OK)
        << "the credit came back, or the call is over";
    EXPECT_EQ(p.b.delivered, expired ? 2U : 3U);
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(Lost(p), 0U);
  }
}

// Side a is up and its peer is not yet: the HELLO repeat (500 ms, doubled) runs once at
// the first entry point after the sleep, not once for each missed repeat, and the
// handshake completes when the peer comes up.
TEST(ForwardJump, AHelloThatWaitsForThePeer) {
  TPP_SKIP_WITHOUT_COUNTERS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    (void)tpp_link_transport_up(p.a.l(), 0x11223344U, p.a.now);
    p.Settle();  // the first HELLO goes nowhere: b is not up
    const std::uint32_t before = p.a.Count(&tpp_link_counters::packets_out);
    p.Sleep(c.ms, c.who);
    Row("hello", c, p);
    EXPECT_EQ(p.a.Count(&tpp_link_counters::packets_out) - before, c.ms >= 500 ? 1U : 0U)
        << "one repeat, not one for each that was missed";
    EXPECT_EQ(tpp_link_get_state(p.a.l()),
              static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
    (void)tpp_link_transport_up(p.b.l(), 0xD4C3B2A1U, p.b.now);
    p.Run(9000);  // the repeat of a is at most 4000 ms away
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
  }
}

}  // namespace
