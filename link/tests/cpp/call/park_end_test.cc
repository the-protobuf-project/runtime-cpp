// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/park_end_test.cc A reply that the layer keeps for the core
 * (Limits::parked) is dropped when its call ends before it could be sent: the caller
 * cancels, the deadline passes, the session is lost, closed or down. It is never sent,
 * its entry is free at once (not only when the position frees), and a streaming handler
 * that had answered is not told Step::Ended. The calls of both directions on one channel
 * as in twoway_test.cc, with B's acknowledgement of A's REQUEST lost so that A's position
 * stays held. @ingroup link_tests */
#include <optional>

#include "link/tests/cpp/rig/stream_end_rig.hpp"
#include "link/tests/cpp/rig/twoway_rig.hpp"

namespace tpp_test {
namespace {

/// How many units of the trace are a REPLY of A (type 2 of the message layer, "1222"
/// after the letter).
int RepliesOfA(const std::vector<std::string>& trace) {
  int n = 0;
  for (const std::string& s : trace) {
    n += s.rfind("A> 1222", 0) == 0 ? 1 : 0;
  }
  return n;
}

/// A call of B whose reply is kept at A, ended by cause (Cancelled, Down, Closed, Lost);
/// then the clock runs on: the entry is free, no REPLY of A is ever sent.
void CheckDropped(Cause cause) {
  TPP_SKIP_WITHOUT_CALLS();
  Held<kLimits> t;
  int can_send = 0;
  ASSERT_TRUE(t.w.p.a
                  .on_event([&can_send](const Event& e) {
                    can_send += e.code == Ev::CanSend ? 1 : 0;
                  })
                  .ok());
  ASSERT_TRUE(t.Start(How::GiveUp, 1));
  ASSERT_EQ(t.w.a.replied.size(), 1U);
  EXPECT_ST(t.w.a.replied[0], Ok);
  ASSERT_EQ(t.w.p.a.parked_replies(), 1U);
  switch (cause) {
    case Cause::Cancelled:
      EXPECT_ST(t.c1.value().cancel(t.w.p.now), Ok);
      break;
    case Cause::Down:
      t.w.p.pa.up = false;
      break;
    case Cause::Closed:
      EXPECT_ST(t.w.p.a.close(0, t.w.p.now), Ok);
      break;
    case Cause::Lost:
      t.w.p.pb.up = false;
      break;
    case Cause::Deadline:
      break;
  }
  t.w.Settle(), ++t.w.p.now;
  t.w.Settle();
  if (cause == Cause::Lost) {  // A learns that B restarted when it has answered the
                               // HELLO: some time later
    t.w.p.pb.up = true;
    for (int i = 0; i < 4000 && t.w.p.a.parked_replies() != 0; ++i) {
      t.w.Run(1);
    }
  }
  EXPECT_EQ(t.w.p.a.parked_replies(), 0U);  // free at once
  EXPECT_EQ(can_send, 0);  // not by a retry: A's REQUEST is still not acknowledged
  t.w.p.pa.up = t.w.p.pb.up = true;
  t.w.Run(4000);
  EXPECT_EQ(t.w.p.a.parked_replies(), 0U);
  EXPECT_EQ(RepliesOfA(t.w.trace), 0);  // the reply of the ended call never left
}

TEST(ParkEnd, ACancelledCallDropsItsReply) {
  CheckDropped(Cause::Cancelled);
}
TEST(ParkEnd, ATransportThatGoesDownDropsTheReply) {
  CheckDropped(Cause::Down);
}
TEST(ParkEnd, ACloseDropsTheReply) {
  CheckDropped(Cause::Closed);
}
TEST(ParkEnd, ASessionLostToTheOtherEndDropsTheReply) {
  CheckDropped(Cause::Lost);
}

/// A streaming call of shape (1 count, 2 echo) served at A, whose handler answers with
/// finish() at Step::Start while A's own REQUEST holds the channel's position (B lost its
/// ACK of it): finish() says Ok, the reply is kept. The call of B asks this deadline.
struct Kept {
  Pair<> p;                 ///< The links.
  Log g;                    ///< What the handler saw.
  Caller k;                 ///< The call of B.
  std::optional<Call> own;  ///< The call of A that holds the position.
  /// Opens the session, issues the call of A and then the call of B; false when one is
  /// refused.
  bool Start(int shape, std::uint32_t deadline) {
    const Method<Interval, Interval> plain{
        .id = 35,
        .channel =
            shape == 1 ? 2u : 3u};  // on the channel of the shape; nobody serves it at B
    if (!p.Open()) {
      return false;
    }
    g.mode = Mode::Finish;
    if (!ServeShape(p, shape, g)) {
      return false;
    }
    p.pb.drop_all = true;  // the ACK of B (NoHandler) is lost
    auto r = p.a.call(plain, Interval{1}, 60000, [](const Outcome<Interval>&) {}, p.now);
    if (!r) {
      return false;
    }
    own.emplace(std::move(r.value()));
    p.Settle();
    p.pb.drop_all = false;  // A's REQUEST is unacknowledged: the position is held at A
    if (!BeginShape(p, shape, k, deadline)) {
      return false;
    }
    p.Settle();
    return true;
  }
};

TEST(ParkEnd, AKeptFinishIsSentWhenThePositionFrees) {
  TPP_SKIP_WITHOUT_STREAMING();
  Kept t;
  ASSERT_TRUE(t.Start(1, 60000));
  ASSERT_TRUE(t.g.answered);
  EXPECT_TRUE(t.k.done.empty());
  EXPECT_EQ(t.p.a.parked_replies(), 1U);
  EXPECT_TRUE(RunUntil(
      t.p, [&t] { return !t.k.done.empty(); },
      5000));  // A's REQUEST is sent again, B acknowledges it, the position frees
  ASSERT_EQ(t.k.done.size(), 1U);
  EXPECT_TRUE(t.k.done[0] == Rpc::Ok);
  EXPECT_EQ(t.p.a.parked_replies(), 0U);
  EXPECT_EQ(t.g.Count(Step::Ended), 0);
}

/// The call of shape is ended by cause: its reply that was kept is dropped, and the
/// handler that had answered is not told Step::Ended.
void CheckNoEnded(int shape, Cause cause) {
  TPP_SKIP_WITHOUT_STREAMING();
  Kept t;
  Pair<>& p = t.p;
  Log const& g = t.g;
  Caller& k = t.k;
  ASSERT_TRUE(t.Start(shape, cause == Cause::Deadline ? 200 : 60000));
  ASSERT_TRUE(g.answered);  // finish() said Ok: taken
  ASSERT_EQ(p.a.parked_replies(), 1U);
  EndBy(p, cause, k, true);
  EXPECT_EQ(p.a.parked_replies(), 0U);
  EXPECT_EQ(g.Count(Step::Ended),
            0);  // the handler answered: no Step::Ended, as after an accepted finish
  if (cause != Cause::Down) {  // a transport that went down at A tells B nothing until
                               // its own timers run out
    ASSERT_EQ(k.done.size(), 1U);
    EXPECT_TRUE(k.done[0] != Rpc::Ok);
  }
  p.Run(400);
  EXPECT_EQ(g.Count(Step::Ended), 0);
}

#define TPP_PARK_END_TESTS(Cause_)              \
  TEST(ParkEnd, ACount##Cause_##KeepsNoEnded) { \
    CheckNoEnded(1, Cause::Cause_);             \
  }                                             \
  TEST(ParkEnd, AnEcho##Cause_##KeepsNoEnded) { \
    CheckNoEnded(2, Cause::Cause_);             \
  }
TPP_PARK_END_TESTS(Cancelled)
TPP_PARK_END_TESTS(Deadline)
TPP_PARK_END_TESTS(Lost)
TPP_PARK_END_TESTS(Closed)
TPP_PARK_END_TESTS(Down)

}  // namespace
}  // namespace tpp_test
