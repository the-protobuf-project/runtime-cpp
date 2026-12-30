// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/park_test.cc A reply that the core refuses with WouldBlock
 * is kept by the layer (Limits::parked) and sent at the next Ev::CanSend, oldest first on
 * a channel. The two-way case of twoway_test.cc, with a handler that replies inside
 * itself and keeps nothing; the order of two kept replies; the entries full; a position
 * that never frees; parked = 0. What happens to a kept reply when its call ends:
 * park_end_test.cc. @ingroup link_tests */
#include "link/tests/cpp/rig/twoway_rig.hpp"

namespace tpp_test {
namespace {

/// The limits of the rig with two entries for kept replies (and two served calls, so both
/// can be kept).
constexpr Limits kTwo{.max_packet = 244,
                      .mtu = 20,
                      .channels = 4,
                      .max_message = 256,
                      .rx_slots = 2,
                      .tx_slots = 2,
                      .max_calls = 2,
                      .handlers = 4,
                      .parked = 2};

/// A call of each side at the same turn; the handlers of kAskA (A) and kAskB (B) answer
/// as the nodes say.
struct Both {
  World<kLimits> w;                               ///< The links.
  Result<Call> ca = Status::Io, cb = Status::Io;  ///< The calls.
  /// Opens the session and issues the calls: the REQUEST of each side is queued before
  /// either arrives.
  bool Start(std::uint32_t deadline = 500) {
    if (!w.Start()) {
      return false;
    }
    ca = w.p.a.call(kAskB, Interval{1}, deadline, Done{&w.a}, w.p.now);
    cb = w.p.b.call(kAskA, Interval{1}, deadline, Done{&w.b}, w.p.now);
    return ca && cb;
  }
};

TEST(Park, ReplyInsideTheHandlerIsKeptAndBothCallsEndOkByTheNextTurn) {
  for (const How how : {How::GiveUp, How::Busy}) {
    Both t;
    t.w.a.how = t.w.b.how = how;  // Busy would only be answered to a WouldBlock, which
                                  // the handler no longer sees
    ASSERT_TRUE(t.Start());
    t.w.Run(1);
    t.w.Print(
        "both call at the same turn, handlers reply inside, the layer keeps the replies");
    ASSERT_EQ(t.w.a.replied.size(), 1U);
    ASSERT_EQ(t.w.b.replied.size(), 1U);
    EXPECT_ST(t.w.a.replied[0], Ok);  // taken: it is sent unless the call ends first
    EXPECT_ST(t.w.b.replied[0], Ok);
    ASSERT_EQ(t.w.a.ended.size(), 1U);
    ASSERT_EQ(t.w.b.ended.size(), 1U);
    EXPECT_TRUE(t.w.a.ended[0] == Rpc::Ok && t.w.b.ended[0] == Rpc::Ok);
    EXPECT_EQ(t.w.a.asked + t.w.b.asked,
              2);  // nobody was told Busy, so nobody sent a request again
    EXPECT_EQ(t.w.p.a.parked_replies() + t.w.p.b.parked_replies(),
              0U);  // and nothing waits
  }
}

TEST(Park, AHandlerThatRefusesTheRequestAfterItsReplyWasKeptLosesTheReply) {
  Held<kLimits> t;  // A's position is held for seconds: only the drop can free the entry
  ASSERT_TRUE(t.Start(How::Refuse, 1));
  ASSERT_EQ(t.w.a.replied.size(), 1U);
  EXPECT_ST(t.w.a.replied[0], Ok);  // kept...
  EXPECT_EQ(t.w.p.a.parked_replies(),
            0U);  // ...and dropped when the handler returned Busy: the request was
                  // refused, so there is nothing to answer
  t.w.Run(150);   // B sends the REQUEST again after 100 ms (spec.md 6.6): the handler is
                  // run again
  ASSERT_GE(t.w.a.replied.size(), 2U);
  EXPECT_ST(t.w.a.replied[1],
            Ok);  // and its reply is not met by a stale one (that would be NotFound)
  EXPECT_GE(t.w.a.asked, 2);
}

TEST(Park, TwoRepliesOnOneChannelLeaveInTheOrderTheyWereGiven) {
  Held<kTwo> t;
  ASSERT_TRUE(t.Start(How::GiveUp));
  ASSERT_EQ(t.w.a.replied.size(), 2U);
  EXPECT_TRUE(t.w.a.replied[0] == Status::Ok &&
              t.w.a.replied[1] ==
                  Status::Ok);  // both kept: the position is A's own REQUEST
  EXPECT_EQ(t.w.p.a.parked_replies(), 2U);
  EXPECT_TRUE(t.w.b.ended.empty());
  t.w.Run(4000);
  t.w.Print(
      "A's REQUEST is acknowledged late, then the two kept replies go one after the "
      "other");
  ASSERT_EQ(t.w.b.ended.size(), 2U);
  EXPECT_TRUE(t.w.b.ended[0] == Rpc::Ok && t.w.b.ended[1] == Rpc::Ok);
  ASSERT_EQ(t.w.b.values.size(), 2U);
  EXPECT_EQ(t.w.b.values[0], 11U);  // the reply to the first call (10 + 1) arrived first
  EXPECT_EQ(t.w.b.values[1], 21U);
  EXPECT_EQ(t.w.a.asked, 2);
  EXPECT_EQ(t.w.p.a.parked_replies(), 0U);
}

TEST(Park, WithNoEntryFreeAReplyIsWouldBlockAndABusyHandlerGetsItAgain) {
  Held<kLimits> t;  // one entry
  ASSERT_TRUE(t.Start(How::Busy));
  ASSERT_GE(t.w.a.replied.size(), 2U);
  EXPECT_ST(t.w.a.replied[0], Ok);  // the first reply is kept
  EXPECT_ST(t.w.a.replied[1],
            WouldBlock);  // the entry is taken, the channel's position is held: nothing
                          // was queued, the handler answers Busy
  EXPECT_EQ(t.w.p.a.parked_replies(), 1U);
  t.w.Run(4000);
  t.w.Print(
      "one entry: the second call is answered Busy and sent again until the first reply "
      "has gone");
  ASSERT_EQ(t.w.b.ended.size(), 2U);
  EXPECT_TRUE(t.w.b.ended[0] == Rpc::Ok && t.w.b.ended[1] == Rpc::Ok);
  EXPECT_TRUE(t.w.b.values.size() == 2U && t.w.b.values[0] == 11U &&
              t.w.b.values[1] == 21U);  // still in order
  EXPECT_GT(t.w.a.asked, 2);            // the second request came more than once
}

TEST(Park, ThePositionNeverFreesNothingSpinsAndTheDeadlineFreesTheEntry) {
  Both t;
  t.w.a.how = How::GiveUp;
  ASSERT_TRUE(t.w.Start());
  t.w.p.pa.budget = 0;  // A's transport takes nothing from now: its own REQUEST never
                        // leaves, so the position of the channel never frees
  t.w.p.pa.sent = t.w.p.pa.refused = 0;
  t.w.b.how = How::GiveUp;
  t.ca = t.w.p.a.call(kAskB, Interval{1}, 500, Done{&t.w.a}, t.w.p.now);
  t.cb = t.w.p.b.call(kAskA, Interval{1}, 500, Done{&t.w.b}, t.w.p.now);
  ASSERT_TRUE(t.ca && t.cb);
  t.w.Run(1);
  ASSERT_EQ(t.w.a.replied.size(), 1U);
  EXPECT_ST(t.w.a.replied[0], Ok);
  EXPECT_EQ(t.w.p.a.parked_replies(), 1U);
  tpp_link_counters c0{}, c1{};
  ASSERT_TRUE(t.w.p.a.counters(c0).ok());
  t.w.Run(300);
  ASSERT_TRUE(t.w.p.a.counters(c1).ok());
  EXPECT_EQ(t.w.p.a.parked_replies(), 1U);    // still kept: the deadline is at 500 ms
  EXPECT_EQ(c1.would_block, c0.would_block);  // and nobody asks the core again and again
                                              // (a refusal is counted by the core)
  t.w.Run(300);
  tpp_link_counters c2{};
  ASSERT_TRUE(t.w.p.a.counters(c2).ok());
  EXPECT_EQ(t.w.p.a.parked_replies(), 0U);  // the call expired: the entry is free
  EXPECT_GE(c2.calls_expired - c0.calls_expired,
            1U);  // by its deadline (A's own call expired too), not by a lost session
  EXPECT_EQ(c2.sessions_lost, c0.sessions_lost);
  EXPECT_EQ(t.w.p.pa.sent, 0);  // and nothing of A ever went out, the reply least of all
  EXPECT_EQ(t.w.a.asked, 1);
}

TEST(Park, AParkedReplyOfZeroEntriesIsTheOldWouldBlock) {
  World<kNoPark> w;
  w.a.how = w.b.how = How::GiveUp;
  ASSERT_TRUE(w.Start());
  const auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  const auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  ASSERT_EQ(w.a.replied.size(), 1U);
  EXPECT_ST(w.a.replied[0], WouldBlock);
  EXPECT_EQ(w.p.a.parked_replies(), 0U);
  EXPECT_TRUE(w.a.ended.empty());  // nothing was kept, nothing was sent
  static_assert(sizeof(Link<kNoPark>) < sizeof(Link<kLimits>) &&
                kNoPark.park_count() == 0 && kLimits.park_count() == 1);
}

}  // namespace
}  // namespace tpp_test
