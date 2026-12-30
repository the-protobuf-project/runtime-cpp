// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/scenario_test.cc The scenarios of docs/tracing-events.md
 * section 3 with the C core: the order and the fields of the events of both ends, in the
 * text of the Go and Kotlin tests (code, side, channel, kind, call id, seq, status, size,
 * aux). Each runs over two links in memory with a fake clock and a script of lost units.
 * @ingroup link_tests */
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"

namespace tpp_test {
namespace {

using Lines = std::vector<std::string>;
constexpr std::uint32_t kCh = 2, kPubCh = 1, kMethod = 33;

TEST(TraceScenario, UnaryCallWithALaterReply) {
  Pair p;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(p.a.log.Lines(), (Lines{"START s0 ch2 k1 c1 q0 st0 sz2 aux1000",
                                    "FIRST_OUT s0 ch2 k1 c1 q0 st0 sz7 aux0",
                                    "ACKED s0 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "IN s0 ch2 k2 c1 q0 st0 sz2 aux0",
                                    "DONE s0 ch2 k1 c1 q0 st0 sz0 aux0"}));
  EXPECT_EQ(p.b.log.Lines(), (Lines{"IN s1 ch2 k1 c1 q0 st0 sz2 aux0",
                                    "HANDLER_BEGIN s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "HANDLER_END s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "REPLY_QUEUED s1 ch2 k2 c1 q0 st0 sz2 aux0",
                                    "FIRST_OUT s1 ch2 k2 c1 q0 st0 sz5 aux0",
                                    "ACKED s1 ch2 k2 c1 q0 st0 sz0 aux0",
                                    "DONE s1 ch2 k1 c1 q0 st0 sz0 aux0"}));
  const tpp_link_trace
      &x = p.a.log.ev[0],
      &y = p.b.log.ev[0];  // one key at both ends: the caller's nonce and the call id
  EXPECT_EQ(x.my_nonce, 0x1111U);
  EXPECT_EQ(x.my_nonce, y.peer_nonce);
  EXPECT_EQ(x.peer_nonce, y.my_nonce);
  EXPECT_EQ(x.call_id, y.call_id);
  EXPECT_EQ(x.id, kMethod);
  EXPECT_EQ(y.id, kMethod);
  EXPECT_EQ(x.n + 1, p.a.log.ev[1].n);
}

TEST(TraceScenario, AReplyInsideTheHandlerComesBeforeHandlerEnd) {
  Pair p;
  p.b.serve = Serve::kInside;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(p.b.log.Lines(true), (Lines{"IN", "HANDLER_BEGIN", "REPLY_QUEUED",
                                        "HANDLER_END", "FIRST_OUT", "ACKED", "DONE"}));
}

TEST(TraceScenario, AcknowledgedPublish) {
  Pair p;
  ASSERT_TRUE(p.Open());
  ASSERT_EQ(p.a.Publish(kPubCh, kMethod, true, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(p.a.log.Lines(), (Lines{"START s0 ch1 k0 c0 q0 st0 sz2 aux0",
                                    "FIRST_OUT s0 ch1 k0 c0 q0 st0 sz3 aux0",
                                    "ACKED s0 ch1 k0 c0 q0 st0 sz0 aux0",
                                    "DONE s0 ch1 k0 c0 q0 st0 sz0 aux0"}));
  EXPECT_EQ(p.b.log.Lines(), (Lines{"IN s1 ch1 k0 c0 q0 st0 sz2 aux0",
                                    "HANDLER_BEGIN s1 ch1 k0 c0 q0 st0 sz0 aux0",
                                    "HANDLER_END s1 ch1 k0 c0 q0 st0 sz0 aux0"}));
  EXPECT_EQ(p.a.log.ev[0].id, kMethod);
  EXPECT_EQ(p.b.log.ev[0].id, kMethod);
  EXPECT_EQ(p.a.log.ev[0].ackreq, 1U);
}

TEST(TraceScenario, ABestEffortPublishIsDoneWhenItsLastPacketIsTaken) {
  Pair p;
  ASSERT_TRUE(p.Open());
  ASSERT_EQ(p.a.Publish(kPubCh, kMethod, false, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(p.a.log.Lines(true), (Lines{"START", "FIRST_OUT", "DONE"}));
  EXPECT_EQ(p.b.log.Lines(true), (Lines{"IN", "HANDLER_BEGIN", "HANDLER_END"}));
  EXPECT_EQ(p.a.log.ev[0].ackreq, 0U);
  EXPECT_EQ(p.a.log.ev[2].status, 0U);
}

TEST(TraceScenario, CancelledByTheCallerIsDoneBeforeTheCancelGoesOut) {
  Pair p;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 5000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_cancel(p.a.l(), id, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(p.a.log.Lines(), (Lines{"START s0 ch2 k1 c1 q0 st0 sz2 aux5000",
                                    "FIRST_OUT s0 ch2 k1 c1 q0 st0 sz7 aux0",
                                    "ACKED s0 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "DONE s0 ch2 k1 c1 q0 st1 sz0 aux0",
                                    "FIRST_OUT s0 ch2 k3 c1 q1 st0 sz2 aux0",
                                    "ACKED s0 ch2 k3 c1 q1 st0 sz0 aux0"}));
  EXPECT_EQ(p.b.log.Lines(), (Lines{"IN s1 ch2 k1 c1 q0 st0 sz2 aux0",
                                    "HANDLER_BEGIN s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "HANDLER_END s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "IN s1 ch2 k3 c1 q1 st0 sz0 aux0",
                                    "DONE s1 ch2 k1 c1 q0 st1 sz0 aux0"}));
}

TEST(TraceScenario, ADeadlineEndsTheCallAtBothEnds) {
  Pair p;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 100, p.now, &id), TPP_LINK_OK);
  p.Settle();
  p.Run(150);
  for (const Log* l : {&p.a.log, &p.b.log}) {
    int done = 0;
    for (const tpp_link_trace& e : l->ev) {
      if (e.code != TPP_LINK_TR_DONE) {
        continue;
      }
      ++done;
      EXPECT_EQ(e.status, 4U);
    }
    EXPECT_EQ(done, 1);
  }
}

TEST(TraceScenario, OneRetransmissionBeforeTheAck) {
  Pair p(TPP_LINK_TRACE_DEFAULT, true, 100, 3);
  ASSERT_TRUE(p.Open());
  p.drop = [](char from, int n) { return from == 'A' && n == 1; };
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 5000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  p.Run(101);
  ASSERT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(
      p.a.log.Lines(),
      (Lines{"START s0 ch2 k1 c1 q0 st0 sz2 aux5000",
             "FIRST_OUT s0 ch2 k1 c1 q0 st0 sz7 aux0",
             "RETX s0 ch2 k1 c1 q0 st0 sz7 aux1", "ACKED s0 ch2 k1 c1 q0 st0 sz0 aux0",
             "IN s0 ch2 k2 c1 q0 st0 sz2 aux0", "DONE s0 ch2 k1 c1 q0 st0 sz0 aux1"}));
}

TEST(TraceScenario,
     RetransmissionThenSessionLoss) {  // the advisor's vector: DONE(UNAVAILABLE) comes
                                       // before SESSION_LOST, with the nonces of the
                                       // session that ended
  Pair p(TPP_LINK_TRACE_DEFAULT, true, 100, 1);
  ASSERT_TRUE(p.Open());
  p.drop = [](char from, int) { return from == 'A'; };
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 60000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  p.Run(800);
  EXPECT_EQ(p.a.log.Lines(), (Lines{"START s0 ch2 k1 c1 q0 st0 sz2 aux60000",
                                    "FIRST_OUT s0 ch2 k1 c1 q0 st0 sz8 aux0",
                                    "RETX s0 ch2 k1 c1 q0 st0 sz8 aux1",
                                    "DONE s0 ch2 k1 c1 q0 st14 sz0 aux1",
                                    "SESSION_LOST s0 ch0 k0 c0 q0 st0 sz0 aux1"}));
  const tpp_link_trace &first = p.a.log.ev[0], &lost = p.a.log.ev[4];
  EXPECT_EQ(lost.my_nonce, first.my_nonce);
  EXPECT_EQ(lost.peer_nonce, first.peer_nonce);
  EXPECT_EQ(lost.my_nonce, 0x1111U);
  for (std::size_t i = 0; i < p.a.log.ev.size(); ++i) {
    EXPECT_EQ(p.a.log.ev[i].n, first.n + i);  // no gap
  }
  EXPECT_TRUE(p.b.log.ev.empty());
}

TEST(TraceScenario, ALostSessionEndsTheServedCallBeforeSessionLost) {
  Pair p;
  ASSERT_TRUE(p.Open());
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 60000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_transport_down(p.b.l(), p.now), TPP_LINK_OK);
  EXPECT_EQ(p.b.log.Lines(), (Lines{"IN s1 ch2 k1 c1 q0 st0 sz2 aux0",
                                    "HANDLER_BEGIN s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "HANDLER_END s1 ch2 k1 c1 q0 st0 sz0 aux0",
                                    "DONE s1 ch2 k1 c1 q0 st14 sz0 aux0",
                                    "SESSION_LOST s0 ch0 k0 c0 q0 st0 sz0 aux4"}));
}

}  // namespace
}  // namespace tpp_test
