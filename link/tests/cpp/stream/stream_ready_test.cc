// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_ready_test.cc A sender that was refused is told
 * when it can send again (Step::Ready): once for the refusals before an Ev::CanSend,
 * never without a refusal, never after the call ended. A slow consumer holds its items
 * (keep), so the credit comes back only when it consumes. The caller's side is in
 * stream_ready_caller_test.cc. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_ready_rig.hpp"

namespace tpp_test {
namespace {

TEST(StreamReady, AServedHandlerIsToldOnceAfterTheRefusalsOfOneWait) {
  TPP_SKIP_WITHOUT_STREAMING();
  SlowCall s;
  ASSERT_TRUE(s.Start());
  EXPECT_EQ(s.SendUntilRefused(),
            4U);  // the window of the caller: items 1..4 go, the fifth is refused
  EXPECT_ST(s.d.out.value().send(Interval{5}),
            WouldBlock);  // refused again: still one mark
  s.p.Run(200);
  EXPECT_EQ(s.d.ready, 0);  // the credit has not come back
  s.Consume(4);
  EXPECT_EQ(s.d.ready, 1);
  s.p.Run(200);
  EXPECT_EQ(s.d.ready, 1);  // once, not at every turn
  EXPECT_ST(s.d.out.value().send(Interval{5}), Ok);
  EXPECT_EQ(s.got, 4U);
}

TEST(StreamReady, ASenderRefusedAgainInReadyIsToldAgainAfterThat) {
  TPP_SKIP_WITHOUT_STREAMING();
  SlowCall s;
  ASSERT_TRUE(s.Start());
  s.d.resend = true;  // Ready sends items until one is refused: by the credit, or by the
                      // channel's position that its own last item holds
  EXPECT_EQ(s.SendUntilRefused(), 4U);
  s.Consume(4);
  EXPECT_EQ(
      s.d.next,
      9U);  // items 5..8 went, every refusal in between was followed by another Ready
  const int first = s.d.ready;
  EXPECT_GE(first, 1);
  s.p.Run(200);
  EXPECT_EQ(s.d.ready, first);  // and at the credit's end it stops
  s.Consume(4);
  EXPECT_EQ(s.d.next, 13U);
  EXPECT_GT(s.d.ready, first);
}

TEST(StreamReady, NothingIsToldToASenderThatWasNotRefused) {
  TPP_SKIP_WITHOUT_STREAMING();
  SlowCall s;
  ASSERT_TRUE(s.Start());
  EXPECT_ST(s.d.out.value().send(Interval{1}), Ok);
  s.p.Settle();
  EXPECT_ST(s.d.out.value().send(Interval{2}), Ok);
  s.p.Settle();
  Events ea;
  s.p.a.on_event([&ea](const Event& e) { ea.all.push_back(e); });
  RaiseCanSend(s.p, s.p.a);
  EXPECT_GE(ea.Count(Ev::CanSend), 1);  // an Ev::CanSend came, for another send
  s.Consume(2);
  s.p.Run(200);
  EXPECT_EQ(s.d.ready, 0);
}

TEST(StreamReady, NothingIsToldAfterTheCallEnded) {
  TPP_SKIP_WITHOUT_STREAMING();
  SlowCall s;
  ASSERT_TRUE(s.Start());
  (void)s.d.SendUntilRefused();
  EXPECT_ST(s.call.value().cancel(s.p.now),
            Ok);  // the caller gives the call up while the device waits for credit
  s.p.Settle();
  EXPECT_EQ(s.d.ended, 1);
  RaiseCanSend(s.p, s.p.a);
  s.p.Run(200);
  EXPECT_EQ(s.d.ready, 0);
  SlowCall t;  // the handler's own finish() ends the call for it
  ASSERT_TRUE(t.Start());
  (void)t.d.SendUntilRefused();
  EXPECT_ST(t.d.out.value().finish(), Ok);
  RaiseCanSend(t.p, t.p.a);
  t.p.Run(200);
  EXPECT_EQ(t.d.ready, 0);
  EXPECT_EQ(t.d.ended, 0);
}

TEST(StreamReady, TheHandlerOfBothStreamsIsToldToo) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  std::optional<StreamReply<Interval>> out;
  int ready = 0, refused = 0;
  std::uint32_t id = 0;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(
      p.a.serve(kEcho, [&](Incoming<Interval>& in, StreamReply<Interval> r) -> Status {
        if (in.step == Step::Start) {
          out = r;
        }
        if (in.step == Step::Ready) {
          ++ready;
        }
        if (in.step == Step::Item && !out->send(Interval{in.value->ms * 2}).ok()) {
          ++refused;  // the item is taken, the answer is lost: the test counts
        }
        return Status::Ok;
      }));
  Result<RequestStreamCall<Interval>> c = p.b.call(
      kEcho, 60000, [&id](Incoming<Interval>& in) { id = in.call_id, in.keep(); },
      [](Rpc) {}, p.now);
  ASSERT_TRUE(c);
  p.Settle();
  for (std::uint32_t i = 1; i <= 6; ++i) {
    EXPECT_ST(c.value().send(Interval{i}, p.now), Ok);
    p.Settle();
  }
  EXPECT_EQ(refused,
            2);  // the caller's window of 4: the answers to items 5 and 6 were refused
  EXPECT_EQ(ready, 1);  // two refusals, one Ready; it came with the next Ev::CanSend (a
                        // signal to try again, not a promise of credit)
  EXPECT_ST(p.b.consume(Side::Caller, id, 4, p.now), Ok);
  p.Run(200);
  EXPECT_EQ(ready, 1);  // the handler sent nothing more, so nothing was refused, so
                        // nothing more is told
  EXPECT_FALSE(c.value().ready());  // the caller's own sends were never refused
}

}  // namespace
}  // namespace tpp_test
