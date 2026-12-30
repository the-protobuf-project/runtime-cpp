// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_edges_test.cc The edges of the typed streaming
 * layer: the slot table and its empty form, the refusals of serve and call when this link
 * has no window, when the peer has none, and when the build has no streaming (spec.md
 * section 7.7: a typed layer refuses a streaming method before it sends the REQUEST).
 * @ingroup link_tests */
#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

/// kLimits with another window.
constexpr Limits WithWindow(std::uint32_t w) {
  Limits l = kLimits;
  l.stream_window = w;
  return l;
}

static_assert(std::is_empty_v<StreamSlots<0>> && !std::is_empty_v<StreamSlots<1>>);

TEST(StreamEdges, TheSlotTableTakesFindsAndReleases) {
  StreamSlots<2> mem;
  StreamTable t;
  EXPECT_EQ(t.size(), 0U);
  EXPECT_TRUE(t.take(true, 1) == nullptr);  // nothing bound: no slot
  t.bind(mem.data(), 2);
  ASSERT_EQ(t.size(), 2U);
  const StreamSlot* callee = t.take(true, 7);
  StreamSlot* caller = t.take(false, 0);  // a caller slot waits for the id of its call
  ASSERT_TRUE(callee != nullptr && caller != nullptr && callee != caller);
  EXPECT_TRUE(t.take(true, 8) == nullptr);  // both used
  EXPECT_TRUE(t.find(true, 7) == callee);
  EXPECT_TRUE(t.find(false, 7) == nullptr);  // the other table
  EXPECT_TRUE(t.find(false, 0) == caller);
  caller->call_id = 9;
  EXPECT_TRUE(t.find(false, 9) == caller);
  t.release(true, 7);
  EXPECT_TRUE(t.find(true, 7) == nullptr);
  EXPECT_TRUE(t.take(true, 8) == callee);  // the freed slot is cleared and used again
  EXPECT_EQ(callee->taken, 0U);
  t.release_all(false);  // the caller table only
  EXPECT_TRUE(t.find(false, 9) == nullptr);
  EXPECT_TRUE(t.find(true, 8) == callee);
  t.release_all(true);
  EXPECT_TRUE(t.find(true, 8) == nullptr);
  t.release(true, 99);  // no slot: nothing happens
}

TEST(StreamEdges, AStreamingMethodNeedsAWindowAtThisLink) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<WithWindow(0), kLimits> p;
  ASSERT_TRUE(p.Open());
  const auto none = [](Incoming<Interval>&, Reply<Interval>) {};
  EXPECT_ST(p.a.serve(kSum, none), Unsupported);  // it could not take an item
  EXPECT_ST(p.a.serve(kCount, [](Incoming<Interval>&, StreamReply<Interval>) {}),
            Unsupported);
  EXPECT_ST(p.a.serve(kEcho, [](Incoming<Interval>&, StreamReply<Interval>) {}),
            Unsupported);
  EXPECT_ST(
      p.a.call(kSum, 1000, [](const Outcome<Interval>&) {}, p.now).status(), Unsupported);
  EXPECT_ST(
      p.a.call(
             kCount, Interval{3}, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
          .status(),
      Unsupported);
  EXPECT_ST(p.a.call(
                   kEcho, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
                .status(),
            Unsupported);
  EXPECT_ST(p.b.serve(kSum, [](Incoming<Interval>&, Reply<Interval>) {}),
            Ok);  // the other end has one
}

TEST(StreamEdges, ACallToAPeerWithoutAWindowIsRefusedBeforeTheRequest) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<kLimits, WithWindow(0)> p;
  ASSERT_TRUE(p.Open());
  const int before = p.pa.sent;
  EXPECT_ST(
      p.a.call(kSum, 1000, [](const Outcome<Interval>&) {}, p.now).status(), Unsupported);
  EXPECT_ST(
      p.a.call(
             kCount, Interval{3}, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
          .status(),
      Unsupported);
  EXPECT_ST(p.a.call(
                   kEcho, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
                .status(),
            Unsupported);
  p.Settle();
  EXPECT_EQ(p.pa.sent, before);  // nothing was sent, and no call stays open
  const Result<Call> plain = p.a.call(
      Method<Interval, Interval>{.id = 35, .channel = 1}, Interval{1}, 500,
      [](const Outcome<Interval>&) {}, p.now);
  EXPECT_TRUE(plain);  // an ordinary call is not refused
}

TEST(StreamEdges, WithoutTheFeatureTheTypedStreamingCallsAreUnsupported) {
  TPP_SKIP_WITH_STREAMING();
  Pair<> p;
  p.Open();
  EXPECT_ST(p.a.serve(kSum, [](Incoming<Interval>&, Reply<Interval>) {}), Unsupported);
  EXPECT_ST(p.a.serve(kCount, [](Incoming<Interval>&, StreamReply<Interval>) {}),
            Unsupported);
  EXPECT_ST(p.a.serve(kEcho, [](Incoming<Interval>&, StreamReply<Interval>) {}),
            Unsupported);
  EXPECT_ST(
      p.b.call(kSum, 1000, [](const Outcome<Interval>&) {}, p.now).status(), Unsupported);
  EXPECT_ST(
      p.b.call(
             kCount, Interval{3}, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
          .status(),
      Unsupported);
  EXPECT_ST(p.b.call(
                   kEcho, 1000, [](Incoming<Interval>&) {}, [](Rpc) {}, p.now)
                .status(),
            Unsupported);
}

TEST(StreamEdges, TheRightToAnswerKeepsItsCallAndFailsWithAStatus) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  std::uint32_t seen = 0;
  ASSERT_TRUE(p.a.serve(
      kCount, [&seen](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        if (in.step != Step::Start) {
          return Status::Ok;
        }
        seen = out.call_id();
        return out.fail(Rpc::FailedPrecondition);
      }));
  Rpc end = Rpc::Unknown;
  Result<Call> c = p.b.call(
      kCount, Interval{1}, 1000, [](Incoming<Interval>&) {}, [&end](Rpc r) { end = r; },
      p.now);
  ASSERT_TRUE(c);
  p.Settle();
  EXPECT_EQ(seen, c.value().id());
  EXPECT_TRUE(end == Rpc::FailedPrecondition);
}

}  // namespace
}  // namespace tpp_test
