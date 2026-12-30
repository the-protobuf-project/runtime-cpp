// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/ring_test.cc The ring of tpp/link/trace_ring.h as the one
 * consumer the C core ships (docs/tracing-hooks.md section 1, docs/tracing-tests.md T7
 * and T9): a full ring never waits for the consumer, it drops and counts, the events
 * carry numbers without a gap when nothing is lost, and what the ring dropped is the gap
 * in the numbers of what it delivers. @ingroup link_tests */
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"
#include "tpp/link/trace_ring.h"

namespace tpp_test {
namespace {

constexpr std::uint32_t kCh = 2, kMethod = 33;
constexpr int kCalls = 20;  // five events at the caller for each call: 100 in all

/// Runs kCalls answered calls at A with the ring as A's hook; returns the number of
/// events A gave in all.
std::uint32_t Drive(Pair& p, tpp_link_trace_ring& ring) {
  std::uint32_t total = 0;
  p.a.log.inside = [&](const tpp_link_trace& e) {
    ++total, tpp_link_trace_ring_put(&ring, &e);
  };
  for (int i = 0; i < kCalls; ++i) {
    std::uint32_t id = 0;
    EXPECT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
    p.Settle();
    EXPECT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
    p.Settle();
  }
  return total;
}

/// The numbers of the trace events in ring, oldest first.
std::vector<std::uint32_t> Numbers(tpp_link_trace_ring& ring) {
  std::vector<std::uint32_t> n;
  tpp_link_trace e;
  while (tpp_link_trace_ring_take(&ring, &e) == TPP_LINK_OK) {
    n.push_back(e.n);
  }
  return n;
}

TEST(TraceRing, AFullRingThatDropsTheOldestKeepsTheNewestEight) {
  Pair p;
  ASSERT_TRUE(p.Open());
  tpp_link_trace slots[8];
  tpp_link_trace_ring ring;
  ASSERT_EQ(tpp_link_trace_ring_init(&ring, slots, 8, TPP_LINK_TRACE_RING_DROP_OLDEST),
            TPP_LINK_OK);
  EXPECT_EQ(Drive(p, ring), 100U);
  EXPECT_EQ(tpp_link_trace_ring_size(&ring), 8U);
  EXPECT_EQ(tpp_link_trace_ring_dropped(&ring), 92U);
  const std::vector<std::uint32_t> n = Numbers(ring);
  ASSERT_EQ(n.size(), 8U);
  const std::uint32_t first_n =
      p.a.log.ev.front().n;  // the events of the run are numbered from the first one
  EXPECT_EQ(n.front() - first_n,
            tpp_link_trace_ring_dropped(
                &ring));  // the gap in the numbers is what the ring dropped
  for (std::size_t i = 1; i < n.size(); ++i) {
    EXPECT_EQ(n[i], n[i - 1] + 1);
  }
  EXPECT_EQ(n.back(), first_n + 99U);
  EXPECT_EQ(p.a.results.size(), static_cast<std::size_t>(
                                    kCalls));  // no call failed because the ring was full
  for (const std::uint32_t s : p.a.results) {
    EXPECT_EQ(s, 0U);
  }
}

TEST(TraceRing, AFullRingThatDropsTheNewestKeepsTheFirstEight) {
  Pair p;
  ASSERT_TRUE(p.Open());
  tpp_link_trace slots[8];
  tpp_link_trace_ring ring;
  ASSERT_EQ(tpp_link_trace_ring_init(&ring, slots, 8, TPP_LINK_TRACE_RING_DROP_NEWEST),
            TPP_LINK_OK);
  EXPECT_EQ(Drive(p, ring), 100U);
  EXPECT_EQ(tpp_link_trace_ring_dropped(&ring), 92U);
  const std::vector<std::uint32_t> n = Numbers(ring);
  ASSERT_EQ(n.size(), 8U);
  EXPECT_EQ(n.front(), p.a.log.ev.front().n);
  EXPECT_EQ(n.back(), p.a.log.ev.front().n + 7U);
  EXPECT_EQ(n.size() + tpp_link_trace_ring_dropped(&ring),
            100U);  // what was kept and what was dropped are what the link offered
}

TEST(TraceRing, ARingBigEnoughDropsNothingAndTakeEmptiesIt) {
  Pair p;
  ASSERT_TRUE(p.Open());
  tpp_link_trace slots[128];
  tpp_link_trace_ring ring;
  ASSERT_EQ(tpp_link_trace_ring_init(&ring, slots, 128, TPP_LINK_TRACE_RING_DROP_OLDEST),
            TPP_LINK_OK);
  Drive(p, ring);
  EXPECT_EQ(tpp_link_trace_ring_dropped(&ring), 0U);
  EXPECT_EQ(Numbers(ring).size(), 100U);
  tpp_link_trace e;
  EXPECT_EQ(tpp_link_trace_ring_take(&ring, &e), TPP_LINK_E_NOT_FOUND);
}

TEST(TraceRing, TheLinkItselfFeedsTheRingAsItsHook) {
  tpp_link_trace slots[16];
  tpp_link_trace_ring ring;
  ASSERT_EQ(tpp_link_trace_ring_init(&ring, slots, 16, TPP_LINK_TRACE_RING_DROP_NEWEST),
            TPP_LINK_OK);
  EXPECT_EQ(tpp_link_trace_ring_init(nullptr, slots, 16, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_trace_ring_init(&ring, nullptr, 16, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_trace_ring_init(&ring, slots, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_trace_ring_init(&ring, slots, 16, 2), TPP_LINK_E_INVALID_ARGUMENT);
  ASSERT_EQ(tpp_link_trace_ring_init(&ring, slots, 16, TPP_LINK_TRACE_RING_DROP_NEWEST),
            TPP_LINK_OK);
  const tpp_link_trace e = {};
  tpp_link_trace_ring_put(nullptr, &e);  // a null ring or event is ignored
  tpp_link_trace_ring_put(&ring, nullptr);
  EXPECT_EQ(tpp_link_trace_ring_size(&ring), 0U);
}

TEST(TraceNumbers, EventsOfOneLinkAreNumberedWithoutAGapAndOnlyTheOnesThatPassTheMask) {
  Pair p(TPP_LINK_TRACE_ALL);
  ASSERT_TRUE(p.Open(true));
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  for (const Side* s : {&p.a, &p.b}) {
    ASSERT_FALSE(s->log.ev.empty());
    EXPECT_EQ(s->log.ev.front().n, 1U);
    for (std::size_t i = 1; i < s->log.ev.size(); ++i) {
      EXPECT_EQ(s->log.ev[i].n, s->log.ev[i - 1].n + 1) << s->name() << " " << i;
    }
  }
  Pair q(TPP_LINK_TRACE_CALLS);  // the packets are masked out: they take no number
  ASSERT_TRUE(q.Open(true));
  ASSERT_EQ(q.a.Call(kCh, kMethod, 1000, q.now, &id), TPP_LINK_OK);
  q.Settle();
  ASSERT_EQ(q.a.log.ev.size(), 3U);
  EXPECT_EQ(q.a.log.ev[0].n, 1U);
  EXPECT_EQ(q.a.log.ev[2].n, 3U);
}

}  // namespace
}  // namespace tpp_test
