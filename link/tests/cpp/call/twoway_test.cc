// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/twoway_test.cc Two calls in opposite directions on one
 * channel, with the typed API, and a trace of every unit on the wire (a Port of rig.hpp,
 * tapped). The first two tests are about a link that keeps no reply (kNoPark);
 * park_test.cc is about the same calls with the reply kept by the layer.
 * @ingroup link_tests */
#include "link/tests/cpp/rig/twoway_rig.hpp"

namespace tpp_test {
namespace {

TEST(TwoWay, ReplyInsideTheHandlerIsRefusedWhileTheOwnRequestIsQueued) {
  World<kNoPark> w;
  w.a.how = w.b.how = How::GiveUp;
  ASSERT_TRUE(w.Start());
  const auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  const auto cb =
      w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);  // the same turn
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  w.Print("both call at the same turn, handlers reply inside and give up");
  ASSERT_EQ(w.a.replied.size(), 1U);
  ASSERT_EQ(w.b.replied.size(), 1U);
  EXPECT_ST(
      w.a.replied[0],
      WouldBlock);  // each side's own REQUEST sat in its slot, taken or not acknowledged
                    // yet (spec.md 6.7: the channel holds an acknowledged message)
  EXPECT_ST(w.b.replied[0], WouldBlock);
  EXPECT_TRUE(w.a.ended.empty() && w.b.ended.empty());  // the refused replies were never
                                                        // sent, and the handlers gave up
  w.Run(600);
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(
      w.a.ended[0] ==
      Rpc::DeadlineExceeded);  // nothing came: each caller waited for its deadline
  EXPECT_TRUE(w.b.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_EQ(w.a.asked + w.b.asked,
            2);  // and nobody sent a request again: Ok was answered
}

TEST(TwoWay, BusyOnAWouldBlockReplyRepeatsInStepUntilTheDeadlines) {
  World<kNoPark> w;
  w.a.how = w.b.how = How::Busy;
  ASSERT_TRUE(w.Start());
  const auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  const auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(600);
  w.Print(
      "both call at the same turn, handlers reply inside and answer Busy to WouldBlock");
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_TRUE(w.b.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_GE(w.a.asked, 3);  // the REQUEST was sent again after 100 and 200 ms
                            // (spec.md 6.6) and each time met the other's resend
  EXPECT_GE(w.b.asked, 3);
  for (const Status& s : w.a.replied) {
    EXPECT_ST(s, WouldBlock);
  }
  for (const Status& s : w.b.replied) {
    EXPECT_ST(s, WouldBlock);
  }
}

TEST(TwoWay, ADeferredReplyGoesAsSoonAsTheChannelIsFree) {
  World<> w;
  w.a.how = w.b.how = How::Defer;
  ASSERT_TRUE(w.Start());
  const auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  const auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  w.Print(
      "both call at the same turn, handlers keep the Reply and answer at the next turn");
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::Ok);
  EXPECT_TRUE(w.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(w.a.asked, 1);  // nobody was told Busy: no resend
  EXPECT_EQ(w.b.asked, 1);
}

TEST(TwoWay, CallsOneTurnApartOrOnTwoChannelsDoNotCollide) {
  World<> w;
  ASSERT_TRUE(w.Start());
  const auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  w.Run(1);
  const auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::Ok && w.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(w.a.asked + w.b.asked, 2);  // no Busy, no resend
  constexpr Method<Interval, Interval> kOtherChannel{.id = 34, .channel = 3};
  World<> v;
  ASSERT_TRUE(v.p.Open());
  (void)v.p.a.serve(kOtherChannel, v.a.Handler());
  (void)v.p.b.serve(kAskB, v.b.Handler());
  const auto da = v.p.a.call(kAskB, Interval{1}, 500, Done{&v.a}, v.p.now);
  const auto db = v.p.b.call(kOtherChannel, Interval{1}, 500, Done{&v.b},
                             v.p.now);  // the same turn, another channel
  ASSERT_TRUE(da && db);
  v.Run(5);
  ASSERT_EQ(v.a.ended.size(), 1U);
  ASSERT_EQ(v.b.ended.size(), 1U);
  EXPECT_TRUE(v.a.ended[0] == Rpc::Ok && v.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(v.a.asked + v.b.asked, 2);
}

}  // namespace
}  // namespace tpp_test
