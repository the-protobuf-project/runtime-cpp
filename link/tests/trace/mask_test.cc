// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/mask_test.cc The groups of the mask (docs/tracing-tests.md T6):
 * mask 0 and no hook give no event, the default has no packet or item event, each group
 * alone gives its codes, the packet events are in step with the counters PACKETS_OUT and
 * PACKETS_IN, and every dropped unit has one PKT_DROP. @ingroup link_tests */
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"

namespace tpp_test {
namespace {

using Lines = std::vector<std::string>;
constexpr std::uint32_t kCh = 2, kMethod = 33;

/// A unary call that is served and answered, then a stream call with an item each way and
/// its END: every group has something to say.
void Traffic(Pair& p) {
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_send_item(p.a.l(), id, p.a.body.data(), 2, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_send_ritem(p.b.l(), id, p.b.body.data(), 2, p.now), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_end(p.a.l(), id, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
  p.Settle();
}

/// The trace events of l with this code.
std::uint32_t Counted(const Log& l, std::uint32_t code) {
  std::uint32_t n = 0;
  for (const tpp_link_trace& e : l.ev) {
    n += e.code == code ? 1U : 0U;
  }
  return n;
}

/// The counters of the link of s.
tpp_link_counters Counters(Side& s) {
  tpp_link_counters c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  EXPECT_EQ(tpp_link_get_counters(s.l(), &c), TPP_LINK_OK);
  return c;
}

TEST(TraceMask, MaskZeroCallsNoHookAndNoHookIsFine) {
  Pair p(0);
  ASSERT_TRUE(p.Open(true));
  Traffic(p);
  EXPECT_TRUE(p.a.log.ev.empty());
  EXPECT_TRUE(p.b.log.ev.empty());
  Pair q(TPP_LINK_TRACE_ALL,
         false);  // no hook at all: the same traffic runs and nothing is seen
  ASSERT_TRUE(q.Open(true));
  Traffic(q);
  EXPECT_TRUE(q.a.log.ev.empty());
  EXPECT_EQ(q.a.results.size(), 1U);
}

TEST(TraceMask, TheDefaultHasNoPacketAndNoItemEvent) {
  Pair p(TPP_LINK_TRACE_DEFAULT);
  ASSERT_TRUE(p.Open(true));
  EXPECT_EQ(p.a.log.Lines(true), (Lines{"SESSION_OPEN"}));
  Traffic(p);
  for (const Log* l : {&p.a.log, &p.b.log}) {
    for (const tpp_link_trace& e : l->ev) {
      EXPECT_LT(e.code, static_cast<std::uint32_t>(TPP_LINK_TR_PKT_OUT)) << Log::Line(e);
      if (e.code != TPP_LINK_TR_SESSION_OPEN) {
        EXPECT_LE(e.kind, 3U) << Log::Line(e);
      }
    }
  }
  EXPECT_EQ(Counted(p.a.log, TPP_LINK_TR_START),
            1U);  // the call only: the item and the END have none
}

TEST(TraceMask, SessionAloneGivesTheSessionEvents) {
  Pair p(TPP_LINK_TRACE_SESSION);
  ASSERT_TRUE(p.Open(true));
  Traffic(p);
  EXPECT_EQ(p.a.log.Lines(true), (Lines{"SESSION_OPEN"}));
  ASSERT_EQ(tpp_link_transport_down(p.a.l(), p.now), TPP_LINK_OK);
  EXPECT_EQ(p.a.log.Lines(true), (Lines{"SESSION_OPEN", "SESSION_LOST"}));
}

TEST(TraceMask, CallsAloneGivesTheCallEventsOfMessagesButNotItems) {
  Pair p(TPP_LINK_TRACE_CALLS);
  ASSERT_TRUE(p.Open(true));
  EXPECT_TRUE(p.a.log.ev.empty());
  Traffic(p);
  EXPECT_EQ(p.a.log.Lines(true),
            (Lines{"START", "FIRST_OUT", "ACKED", "IN",
                   "DONE"}));  // the item and END events are not here
}

TEST(TraceMask, ItemsAloneGivesTheItemEventsOfBothDirections) {
  Pair p(TPP_LINK_TRACE_ITEMS);
  ASSERT_TRUE(p.Open(true));
  Traffic(p);
  EXPECT_EQ(
      p.a.log.Lines(),
      (Lines{
          "START s0 ch2 k4 c1 q0 st0 sz2 aux0", "FIRST_OUT s0 ch2 k4 c1 q1 st0 sz4 aux0",
          "ACKED s0 ch2 k4 c1 q1 st0 sz0 aux0", "DONE s0 ch2 k4 c1 q0 st0 sz0 aux0",
          "START s0 ch2 k5 c1 q0 st0 sz0 aux0", "FIRST_OUT s0 ch2 k5 c1 q2 st0 sz2 aux0",
          "ACKED s0 ch2 k5 c1 q2 st0 sz0 aux0", "DONE s0 ch2 k5 c1 q0 st0 sz0 aux0",
          "IN s0 ch2 k6 c1 q0 st0 sz2 aux0", "HANDLER_BEGIN s0 ch2 k6 c1 q0 st0 sz0 aux0",
          "HANDLER_END s0 ch2 k6 c1 q0 st0 sz0 aux0"}));
  EXPECT_EQ(p.b.log.Lines(true), (Lines{"IN", "HANDLER_BEGIN", "HANDLER_END", "START",
                                        "IN", "FIRST_OUT", "ACKED", "DONE"}));
}

TEST(TraceMask, PacketEventsAreInStepWithTheCountersAndTheWire) {
  Pair p(TPP_LINK_TRACE_ALL);
  ASSERT_TRUE(p.Open(true));
  Traffic(p);
  for (Side* s : {&p.a, &p.b}) {
    const tpp_link_counters c = Counters(*s);
    EXPECT_EQ(Counted(s->log, TPP_LINK_TR_PKT_OUT), c.packets_out) << s->name();
    EXPECT_EQ(Counted(s->log, TPP_LINK_TR_PKT_IN), c.packets_in) << s->name();
  }
  EXPECT_EQ(Counted(p.a.log, TPP_LINK_TR_PKT_OUT) + Counted(p.b.log, TPP_LINK_TR_PKT_OUT),
            static_cast<std::uint32_t>(p.sent));
  EXPECT_EQ(Counted(p.a.log, TPP_LINK_TR_PKT_IN) + Counted(p.b.log, TPP_LINK_TR_PKT_IN),
            static_cast<std::uint32_t>(p.sent));  // nothing was lost on this wire
  EXPECT_EQ(
      Counted(p.a.log, TPP_LINK_TR_PKT_DROP) + Counted(p.b.log, TPP_LINK_TR_PKT_DROP),
      0U);
}

TEST(TraceMask, EveryDroppedUnitHasOnePktDropAndOneCounter) {
  Pair p(TPP_LINK_TRACE_ALL);
  ASSERT_TRUE(p.Open(true));
  const tpp_link_counters before = Counters(p.b);
  const std::uint8_t junk[5] = {1, 2, 3, 4, 5};
  (void)tpp_link_receive(p.b.l(), junk, 5, p.now);
  const tpp_link_counters after = Counters(p.b);
  ASSERT_EQ(Counted(p.b.log, TPP_LINK_TR_PKT_DROP), 1U);
  const tpp_link_trace& d = p.b.log.ev.back();
  EXPECT_EQ(d.code, static_cast<std::uint32_t>(TPP_LINK_TR_PKT_DROP));
  EXPECT_EQ(d.size, 5U);
  EXPECT_EQ(after.drop_truncated - before.drop_truncated,
            1U);  // aux is the counter's number in the order of the counters: 11 is
                  // DROP_TRUNCATED, the fourth after the handler counter
  EXPECT_EQ(d.aux, 11U);
  EXPECT_EQ(after.packets_in - before.packets_in,
            1U);  // the counter counts every unit that arrived; a unit that did not parse
                  // gives PKT_DROP and no PKT_IN
  EXPECT_EQ(Counted(p.b.log, TPP_LINK_TR_PKT_IN), before.packets_in);
}

}  // namespace
}  // namespace tpp_test
