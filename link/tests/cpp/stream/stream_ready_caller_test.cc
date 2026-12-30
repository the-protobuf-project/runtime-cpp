// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_ready_caller_test.cc A caller that was refused is
 * told when it can send again (RequestStreamCall::ready()): once for the refusals before
 * an Ev::CanSend, never without a refusal, never after the call ended. The device keeps
 * its items, so the credit comes back only when it consumes. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_ready_rig.hpp"

namespace tpp_test {
namespace {

TEST(StreamReady, ACallerIsToldOnceAfterARefusedSend) {
  TPP_SKIP_WITHOUT_STREAMING();
  HeldItems h;
  ASSERT_TRUE(h.Start());
  EXPECT_FALSE(h.call.value().ready());  // nothing was refused yet
  EXPECT_EQ(h.SendUntilRefused(), 4U);
  EXPECT_ST(h.call.value().send(Interval{9}, h.p.now), WouldBlock);
  h.p.Run(200);
  EXPECT_FALSE(h.call.value().ready());  // no credit yet
  EXPECT_ST(h.p.a.consume(Side::Callee, h.id, 4, h.p.now), Ok);
  h.p.Settle();
  EXPECT_TRUE(h.call.value().ready());   // the grant came: try again
  EXPECT_FALSE(h.call.value().ready());  // reading cleared it
  EXPECT_ST(h.call.value().send(Interval{5}, h.p.now), Ok);
  h.p.Run(200);
  EXPECT_FALSE(h.call.value().ready());  // that send was not refused
}

TEST(StreamReady, ACallerIsNotToldWithoutARefusalOrAfterTheCallEnded) {
  TPP_SKIP_WITHOUT_STREAMING();
  HeldItems h;
  ASSERT_TRUE(h.Start());
  EXPECT_ST(h.call.value().send(Interval{1}, h.p.now), Ok);
  RaiseCanSend(h.p, h.p.b);  // an Ev::CanSend for another send
  h.p.Run(200);
  EXPECT_FALSE(h.call.value().ready());
  EXPECT_EQ(h.SendUntilRefused(), 3U);  // item 1 took a place of the window
  EXPECT_ST(h.call.value().cancel(h.p.now), Ok);
  h.p.Settle();
  RaiseCanSend(h.p, h.p.b);
  EXPECT_FALSE(h.call.value().ready());  // the call is over: nothing to send on
  RequestStreamCall<Interval> empty;
  EXPECT_FALSE(empty.ready());
}

}  // namespace
}  // namespace tpp_test
