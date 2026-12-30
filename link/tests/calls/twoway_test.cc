// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/twoway_test.cc Calls in opposite directions on one channel,
 * with the C core alone (two tpp_link objects over a wire in memory that records every
 * unit). spec.md 6.7: a send says WOULD_BLOCK while the channel has an acknowledged
 * message in flight, a REQUEST that is queued included; 7.4: a REQUEST holds that
 * position until its final ACK, not until its REPLY. So two calls issued at the same turn
 * in opposite directions refuse each other's reply inside the handlers.
 * @ingroup link_tests */
#include <string>

#include "gtest/gtest.h"
#include "two_links.h"

namespace tpp_test {
namespace {

constexpr std::uint32_t kDeadlineExceeded = 4;  ///< google.rpc.Code, spec.md 7.5.

/// How many units of the trace begin with prefix after the letter of the side, e.g.
/// "2021" is a final ACK BUSY on channel 2.
int Units(const TwoLinks& w, const std::string& prefix) {
  int n = 0;
  for (const std::string& s : w.trace) {
    n += s.compare(3, prefix.size(), prefix) == 0 ? 1 : 0;
  }
  return n;
}

/// Both sides call at the same turn on channel 2 (A method 32, B method 33), the deadline
/// 500 ms.
void SameTurn(TwoLinks& w) {
  std::uint32_t ia = 0, ib = 0;
  ASSERT_EQ(w.a.Call(2, 32, 500, w.now, &ia), TPP_LINK_OK);
  ASSERT_EQ(w.b.Call(2, 33, 500, w.now, &ib), TPP_LINK_OK);
}

TEST(TwoWay, TheReplyInsideTheHandlerIsRefusedWhileTheOwnRequestIsQueued) {
  TwoLinks w;
  ASSERT_TRUE(w.Open());
  SameTurn(w);
  w.Run(5);
  ASSERT_EQ(w.b.reply_codes.size(), 1U);
  EXPECT_EQ(
      w.b.reply_codes[0],
      TPP_LINK_E_WOULD_BLOCK);  // B's REQUEST sat in its slot when A's was delivered
  ASSERT_EQ(w.a.reply_codes.size(), 1U);
  EXPECT_EQ(w.a.reply_codes[0],
            TPP_LINK_OK);  // A's own REQUEST had its final ACK by the time B's came
  ASSERT_EQ(w.b.results.size(), 1U);
  EXPECT_EQ(w.b.results[0], 0U);
  EXPECT_TRUE(w.a.results.empty());  // B's handler gave up: no REPLY is coming to A
  w.Run(600);
  ASSERT_EQ(w.a.results.size(), 1U);
  EXPECT_EQ(w.a.results[0], kDeadlineExceeded);
}

TEST(TwoWay, BusyOnAWouldBlockReplyRepeatsInStepUntilTheDeadlines) {
  TwoLinks w;
  w.a.mode = w.b.mode = Side::Mode::kBusy;
  ASSERT_TRUE(w.Open());
  SameTurn(w);
  w.Run(600);
  ASSERT_EQ(w.a.results.size(), 1U);
  ASSERT_EQ(w.b.results.size(), 1U);
  EXPECT_EQ(w.a.results[0], kDeadlineExceeded);
  EXPECT_EQ(w.b.results[0], kDeadlineExceeded);
  EXPECT_GE(w.a.served.size(), 3U);  // sent again after 100 and 200 ms (6.6): every
                                     // resend meets the other side's resend in its slot
  EXPECT_GE(w.b.served.size(), 3U);
  for (const std::int32_t rc : w.a.reply_codes) {
    EXPECT_EQ(rc, TPP_LINK_E_WOULD_BLOCK);
  }
  for (const std::int32_t rc : w.b.reply_codes) {
    EXPECT_EQ(rc, TPP_LINK_E_WOULD_BLOCK);
  }
  EXPECT_GE(Units(w, "2021"),
            6);  // a final ACK BUSY on channel 2 for every REQUEST, three rounds
}

TEST(TwoWay, AKeptReplyAnswersBothAndNothingIsSentAgain) {
  TwoLinks w;
  w.a.mode = w.b.mode = Side::Mode::kDefer;
  ASSERT_TRUE(w.Open());
  SameTurn(w);
  w.Settle();
  ASSERT_EQ(w.a.held.size(), 1U);
  ASSERT_EQ(w.b.held.size(), 1U);
  EXPECT_EQ(w.a.Reply(w.a.held[0], w.now),
            TPP_LINK_OK);  // both REQUESTs have their final ACK: the position is free
  EXPECT_EQ(w.b.Reply(w.b.held[0], w.now), TPP_LINK_OK);
  w.Run(5);
  ASSERT_EQ(w.a.results.size(), 1U);
  ASSERT_EQ(w.b.results.size(), 1U);
  EXPECT_EQ(w.a.results[0] + w.b.results[0], 0U);
  EXPECT_EQ(Units(w, "2021"), 0);  // no BUSY, no resend
}

TEST(TwoWay, ACallOneTurnApartOrOnAnotherChannelIsNotRefused) {
  TwoLinks w;
  w.a.mode = w.b.mode = Side::Mode::kBusy;
  ASSERT_TRUE(w.Open());
  std::uint32_t ia = 0, ib = 0;
  ASSERT_EQ(w.a.Call(2, 32, 500, w.now, &ia), TPP_LINK_OK);
  w.Run(1);
  ASSERT_EQ(
      w.b.Call(2, 33, 500, w.now, &ib),
      TPP_LINK_OK);  // one turn later: A's REQUEST is acknowledged and B has replied
  w.Run(5);
  EXPECT_EQ(w.a.results.size() + w.b.results.size(), 2U);
  EXPECT_EQ(w.a.results[0] + w.b.results[0], 0U);
  EXPECT_EQ(Units(w, "2021"), 0);
  TwoLinks v;
  v.a.mode = v.b.mode = Side::Mode::kBusy;
  ASSERT_TRUE(v.Open());
  ASSERT_EQ(v.a.Call(2, 32, 500, v.now, &ia), TPP_LINK_OK);
  ASSERT_EQ(v.b.Call(3, 33, 500, v.now, &ib),
            TPP_LINK_OK);  // the same turn, another channel
  v.Run(5);
  ASSERT_EQ(v.a.results.size() + v.b.results.size(), 2U);
  EXPECT_EQ(v.a.results[0] + v.b.results[0], 0U);
  EXPECT_EQ(Units(v, "2021"), 0);
}

TEST(TwoWay, ARequestHoldsItsChannelUntilItsFinalAckNotUntilItsReply) {
  TwoLinks w;
  w.a.mode = w.b.mode = Side::Mode::kDefer;
  ASSERT_TRUE(w.Open());
  std::uint32_t ia = 0, ib = 0, ic = 0;
  ASSERT_EQ(w.a.Call(2, 32, 5000, w.now, &ia), TPP_LINK_OK);
  w.Settle();  // B has the request and keeps it: A's call waits for its reply
  ASSERT_EQ(w.b.held.size(), 1U);
  EXPECT_TRUE(w.a.results.empty());
  EXPECT_EQ(
      w.a.Call(2, 32, 5000, w.now, &ic),
      TPP_LINK_OK);  // A: a second call on the same channel, while the first has no reply
  EXPECT_EQ(w.b.Call(2, 33, 5000, w.now, &ib),
            TPP_LINK_OK);  // B: a call in the opposite direction, while it owes A a reply
  w.Settle();
  ASSERT_EQ(w.b.held.size(), 2U);
  ASSERT_EQ(w.a.held.size(), 1U);
  for (const std::uint32_t id :
       w.b.held) {  // window 1 per channel and direction: the second reply goes when the
                    // first has its final ACK
    EXPECT_EQ(w.b.Reply(id, w.now), TPP_LINK_OK);
    w.Settle();
  }
  EXPECT_EQ(w.a.Reply(w.a.held[0], w.now), TPP_LINK_OK);
  w.Run(5);
  EXPECT_EQ(w.a.results.size(), 2U);
  EXPECT_EQ(w.b.results.size(), 1U);
}

}  // namespace
}  // namespace tpp_test
