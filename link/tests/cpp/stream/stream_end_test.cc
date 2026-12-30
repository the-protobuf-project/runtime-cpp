// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_end_test.cc A served streaming call that ends
 * without its handler's own answer is told so: Step::Ended, once, with Cancelled,
 * DeadlineExceeded or Unavailable, for each of the three shapes and each cause; after an
 * accepted finish, fail or reply it is not. Two links over the pair of rig.hpp. The
 * caller's side: stream_done_test.cc. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_end_rig.hpp"

namespace tpp_test {
namespace {

/// The status that Step::Ended must carry for a cause.
Rpc Wanted(Cause c) {
  return c == Cause::Cancelled  ? Rpc::Cancelled
         : c == Cause::Deadline ? Rpc::DeadlineExceeded
                                : Rpc::Unavailable;
}

/// True when the right to answer that the handler kept says that the call is over: send,
/// finish, fail and reply return NotFound (NotOpen after a close or down).
bool AnswersAreOver(Log& g, bool session_open) {
  const auto over = [session_open](Status s) {
    return s == Status::NotFound || (!session_open && s == Status::NotOpen);
  };
  if (g.sr) {
    return over(g.sr->send(Interval{1})) && over(g.sr->finish()) &&
           over(g.sr->fail(Rpc::Internal));
  }
  return g.rp.has_value() && over(g.rp->ok(Interval{1})) &&
         over(g.rp->fail(Rpc::Internal));
}

/// A call of shape ends by cause: the handler is told exactly once, with the status, and
/// its right to answer is over.
void CheckEnded(int shape, Cause cause) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Log g;
  Caller k;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(ServeShape(p, shape, g));
  ASSERT_TRUE(BeginShape(p, shape, k, cause == Cause::Deadline ? 200 : 60000));
  p.Settle();
  ASSERT_TRUE(g.active);
  EndBy(p, cause, k, true);
  ASSERT_EQ(g.ended.size(), 1U);
  EXPECT_TRUE(g.ended[0] == Wanted(cause));
  EXPECT_TRUE(g.steps.back() == Step::Ended);
  EXPECT_FALSE(g.active);
  EXPECT_TRUE(AnswersAreOver(g, cause != Cause::Closed && cause != Cause::Down));
  p.Run(400);  // nothing runs it again: not the deadline, not a later cancel, not the end
               // of a session that is already over
  (void)k.call().cancel(p.now);
  p.Settle();
  EXPECT_EQ(g.Count(Step::Ended), 1);
  EXPECT_EQ(g.ended.size(), 1U);
}

#define TPP_ENDED_TESTS(Cause_)       \
  TEST(StreamEnded, ASum##Cause_) {   \
    CheckEnded(0, Cause::Cause_);     \
  }                                   \
  TEST(StreamEnded, ACount##Cause_) { \
    CheckEnded(1, Cause::Cause_);     \
  }                                   \
  TEST(StreamEnded, AnEcho##Cause_) { \
    CheckEnded(2, Cause::Cause_);     \
  }
TPP_ENDED_TESTS(Cancelled)
TPP_ENDED_TESTS(Deadline)
TPP_ENDED_TESTS(Lost)
TPP_ENDED_TESTS(Closed)
TPP_ENDED_TESTS(Down)

/// A call that the handler answered (Finish, or Fail with a status) and then ended by
/// cause: no Step::Ended follows, even when the answer is still in flight.
void CheckNotEndedAfterAnswer(int shape, Mode mode, bool answer_in_flight) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Log g;
  Caller k;
  g.mode = mode;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(ServeShape(p, shape, g));
  if (answer_in_flight && shape != 0) {
    p.pa.budget =
        0;  // the callee's units are refused: its answer is accepted and stays queued
  }
  ASSERT_TRUE(BeginShape(p, shape, k, 300));
  p.Settle();
  if (answer_in_flight) {
    p.pa.budget = 0;
  }
  if (shape == 0) {
    EXPECT_ST(k.rc.value().end(p.now), Ok);  // the handler of a sum answers at the end
  }
  p.Settle();
  EXPECT_TRUE(g.answered);
  if (!answer_in_flight) {
    ASSERT_TRUE(RunUntil(p, [&] { return !k.done.empty(); }));
    EXPECT_TRUE(k.done[0] == (mode == Mode::Finish ? Rpc::Ok : Rpc::FailedPrecondition));
  }
  (void)k.call().cancel(p.now);  // the caller cancels (or has nothing to cancel)
  p.Run(400);                    // the deadline passes
  EXPECT_EQ(g.Count(Step::Ended), 0);
  (void)p.a.down(p.now);  // and the session is lost
  p.Settle();
  EXPECT_EQ(g.Count(Step::Ended), 0);
  EXPECT_TRUE(g.ended.empty());
}

#define TPP_ANSWERED_TESTS(Name, mode_, flight_)       \
  TEST(StreamEnded, NoneAfter##Name##OfASum) {         \
    CheckNotEndedAfterAnswer(0, Mode::mode_, flight_); \
  }                                                    \
  TEST(StreamEnded, NoneAfter##Name##OfACount) {       \
    CheckNotEndedAfterAnswer(1, Mode::mode_, flight_); \
  }                                                    \
  TEST(StreamEnded, NoneAfter##Name##OfAnEcho) {       \
    CheckNotEndedAfterAnswer(2, Mode::mode_, flight_); \
  }
TPP_ANSWERED_TESTS(AFinish, Finish, false)
TPP_ANSWERED_TESTS(AFail, Fail, false)
TPP_ANSWERED_TESTS(AFinishInFlight, Finish, true)

TEST(StreamEnded, OnlyTheCallThatEndedIsToldAndTheOtherWhenItEnds) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Log g;
  Caller first, second;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(ServeShape(p, 2, g));
  ASSERT_TRUE(BeginShape(p, 2, first, 60000));
  p.Settle();  // the channel carries one request at a time
  ASSERT_TRUE(BeginShape(p, 2, second, 60000));
  p.Settle();
  ASSERT_EQ(g.Count(Step::Start), 2);
  (void)first.call().cancel(p.now);
  p.Settle();
  ASSERT_EQ(g.ended.size(), 1U);
  EXPECT_EQ(g.ended_ids[0], first.call().id());
  EXPECT_TRUE(g.ended[0] == Rpc::Cancelled);
  (void)p.a.down(p.now);  // the call that is still open
  ASSERT_EQ(g.ended.size(), 2U);
  EXPECT_EQ(g.ended_ids[1], second.call().id());
  EXPECT_TRUE(g.ended[1] == Rpc::Unavailable);
}

}  // namespace
}  // namespace tpp_test
