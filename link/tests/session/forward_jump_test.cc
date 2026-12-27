// A clock that jumps forward (api.md section 7.1, "The clock through sleep"): two real links on a wire in memory, one of them or both asleep for 100 ms, 5 s, 60 s or 1 h
// (a single step of the clock, as after FreeRTOS tickless idle or a light sleep), with nothing going on, with an acknowledged publish in flight from either side. What
// the core does is read against the timer rules (spec.md sections 6.4 and 6.5, 8.7). Each case prints one line: run with --test_output=all to read the table.
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/session/jump_cases.h"
#include "link/tests/support/counters.h"

namespace {

using tpp_test::JumpCase;
using tpp_test::JumpPair;
using tpp_test::kJumpCases;
using tpp_test::Lost;
using tpp_test::Row;
using tpp_test::Sleeper;

constexpr std::uint32_t kOpen = TPP_LINK_STATE_OPEN;

// Nothing is running: no timer, so no retransmission, no loss, no event, and a PING afterwards goes through. There is no keep-alive in v1 (spec.md 6.5).
TEST(ForwardJump, AnIdleSessionStaysOpenAndWorks) {
  TPP_SKIP_WITHOUT_COUNTERS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    ASSERT_TRUE(p.Open());
    p.Sleep(c.ms, c.who);
    Row("idle", c, p);
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
    EXPECT_TRUE(p.a.events.empty() && p.b.events.empty());
    EXPECT_EQ(Lost(p), 0U);
    ASSERT_EQ(p.a.Ping(), TPP_LINK_OK);
    p.Settle();
    EXPECT_EQ(p.a.results, std::vector<std::uint32_t>{0U}) << "the PING after the sleep";
  }
}

// A publish of a is in flight (its packet is lost) when a sleeps: the first expiry is one retransmission with one retry used, however long the sleep (spec.md 6.4:
// the timer is armed again when the next packet is taken), and the message arrives once. A jump under the 2000 ms of the timer uses no retry yet.
TEST(ForwardJump, AnAcknowledgedPublishInFlightUsesOneRetryWhateverTheSleep) {
  TPP_SKIP_WITHOUT_COUNTERS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    ASSERT_TRUE(p.Open());
    ASSERT_EQ(p.a.PublishAcked(), TPP_LINK_OK);
    ASSERT_TRUE(JumpPair::Drop(p.a));
    p.Sleep(c.ms, c.who);
    Row("ack A>B", c, p);
    EXPECT_EQ(p.a.Count(&tpp_link_counters::retransmits), c.ms >= 2000 ? 1U : 0U) << "several retries are never charged to one sleep";
    p.Run(30000);
    EXPECT_EQ(p.a.Count(&tpp_link_counters::retransmits), 1U);
    EXPECT_EQ(p.a.results, std::vector<std::uint32_t>{0U});
    EXPECT_EQ(p.b.delivered, 1U) << "at most once, and once";
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
    EXPECT_EQ(Lost(p), 0U);
  }
}

// A publish of b is in flight (lost) while a sleeps. When both clocks jump together, b's one retry is used and all is well. When only a sleeps, b's clock runs: it sends
// again at 2000 ms and 6000 ms and loses the session at 14000 ms (RETRIES, 6.4): a sleep of 60 s with the peer's message unacknowledged is a lost session, correctly,
// and a new one opens when a is back, with nothing of the old one carried over (spec.md 7.6, item 6).
TEST(ForwardJump, APeersAcknowledgedPublishInFlightWhileTheOtherSleeps) {
  TPP_SKIP_WITHOUT_COUNTERS();
  for (const JumpCase& c : kJumpCases) {
    JumpPair p;
    ASSERT_TRUE(p.Open());
    ASSERT_EQ(p.b.PublishAcked(), TPP_LINK_OK);
    ASSERT_TRUE(JumpPair::Drop(p.b));
    p.Sleep(c.ms, c.who);
    Row("ack B>A", c, p);
    const bool peer_gave_up = c.who == Sleeper::kA && c.ms >= 14000;
    EXPECT_EQ(p.b.Count(&tpp_link_counters::sessions_lost), peer_gave_up ? 1U : 0U);
    p.Run(30000);
    EXPECT_EQ(tpp_link_get_state(p.a.l()), kOpen);
    EXPECT_EQ(tpp_link_get_state(p.b.l()), kOpen);
    EXPECT_EQ(p.a.delivered, peer_gave_up ? 0U : 1U);
    EXPECT_EQ(p.b.results, std::vector<std::uint32_t>{peer_gave_up ? TPP_LINK_STATUS_UNAVAILABLE : 0U});
    EXPECT_EQ(p.a.Count(&tpp_link_counters::sessions_opened), peer_gave_up ? 2U : 1U);
  }
}

}  // namespace
