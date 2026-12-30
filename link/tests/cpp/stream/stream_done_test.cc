// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_done_test.cc The caller's side of the end of a
 * streaming call: its done handler runs once, with the status that ended the call (a
 * cancel, the deadline, a lost or closed session, the callee's own answer), for each
 * shape, and the slot of the call is free again. Two links over the pair of rig.hpp. The
 * callee's side: stream_end_test.cc. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_end_rig.hpp"

namespace tpp_test {
namespace {

/// The status that done must be given for a cause.
Rpc Wanted(Cause c) {
  return c == Cause::Cancelled  ? Rpc::Cancelled
         : c == Cause::Deadline ? Rpc::DeadlineExceeded
                                : Rpc::Unavailable;
}

/// A call of shape is open, the callee holds it, and it ends by cause: done runs once
/// with the status, and nothing runs it again.
void CheckDone(int shape, Cause cause) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Log g;
  Caller k;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(ServeShape(p, shape, g));
  ASSERT_TRUE(BeginShape(p, shape, k, cause == Cause::Deadline ? 200 : 60000));
  p.Settle();
  ASSERT_TRUE(g.active);
  ASSERT_TRUE(k.call().pending());
  EndBy(p, cause, k, false);
  ASSERT_EQ(k.done.size(), 1U);
  EXPECT_TRUE(k.done[0] == Wanted(cause));
  EXPECT_FALSE(k.call().pending());
  const int items = k.items;
  p.Run(400);  // neither the deadline nor a later cancel runs it again
  (void)k.call().cancel(p.now);
  p.Settle();
  EXPECT_EQ(k.done.size(), 1U);
  EXPECT_EQ(k.items, items);
  if (cause == Cause::Closed || cause == Cause::Down) {
    return;  // this end has no session: no call can start
  }
  for (int i = 0; i < 5;
       ++i) {  // more calls than slots: the one of the call that ended must be free
    Caller more;
    ASSERT_TRUE(BeginShape(p, shape, more, 60000)) << i;
    p.Settle();
    EXPECT_ST(more.call().cancel(p.now), Ok);
    p.Settle();
  }
}

#define TPP_DONE_TESTS(Cause_)       \
  TEST(StreamDone, ASum##Cause_) {   \
    CheckDone(0, Cause::Cause_);     \
  }                                  \
  TEST(StreamDone, ACount##Cause_) { \
    CheckDone(1, Cause::Cause_);     \
  }                                  \
  TEST(StreamDone, AnEcho##Cause_) { \
    CheckDone(2, Cause::Cause_);     \
  }
TPP_DONE_TESTS(Cancelled)
TPP_DONE_TESTS(Deadline)
TPP_DONE_TESTS(Lost)
TPP_DONE_TESTS(Closed)
TPP_DONE_TESTS(Down)

/// The callee answers with a status: done is given that status, once.
void CheckAnswerReaches(int shape) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Log g;
  Caller k;
  g.mode = Mode::Fail;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(ServeShape(p, shape, g));
  ASSERT_TRUE(BeginShape(p, shape, k, 5000));
  p.Settle();
  if (shape == 0) {
    EXPECT_ST(k.rc.value().end(p.now), Ok);
  }
  ASSERT_TRUE(RunUntil(p, [&] { return !k.done.empty(); }));
  p.Run(100);
  ASSERT_EQ(k.done.size(), 1U);
  EXPECT_TRUE(k.done[0] == Rpc::FailedPrecondition);
  EXPECT_EQ(g.Count(Step::Ended), 0);
}

TEST(StreamDone, TheStatusOfTheCalleesAnswerReachesASum) {
  CheckAnswerReaches(0);
}
TEST(StreamDone, TheStatusOfTheCalleesAnswerReachesACount) {
  CheckAnswerReaches(1);
}
TEST(StreamDone, TheStatusOfTheCalleesAnswerReachesAnEcho) {
  CheckAnswerReaches(2);
}

}  // namespace
}  // namespace tpp_test
