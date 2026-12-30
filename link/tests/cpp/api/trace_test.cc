// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/trace_test.cc Call tracing through the C++ layer
 * (tpp/link/cpp/trace.hpp): the hook as a plain function with a context in Config, the
 * codes and the groups as enums, the events of a served call at both ends, the guard of
 * the hook, and what the link keeps for it. Needs the option TPP_LINK_TRACE (bazel test
 * --//link:trace=true). @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/cpp/rig/twoway_rig.hpp"

namespace tpp_test {
namespace {

/// What a hook saw, and what it does inside.
struct Seen {
  std::vector<TraceEvent> ev;                          ///< The events in order.
  void (*inside)(Seen&, const TraceEvent&) = nullptr;  ///< Run inside the hook, when set.
  /// What the hook's call into the link answered.
  Status inner = Status::Ok;
  Pair<>* pair = nullptr;  ///< The pair a hook may call into.
  /// The hook: a plain function; ctx is the Seen.
  static void Hook(void* ctx, const TraceEvent& e) {
    Seen& s = *static_cast<Seen*>(ctx);
    s.ev.push_back(e);
    if (s.inside != nullptr) {
      s.inside(s, e);
    }
  }
  /// The codes as names.
  std::vector<std::string> Codes() const {
    static const char* const k[] = {
        "?",       "SESSION_OPEN", "SESSION_LOST",  "START",       "FIRST_OUT",    "RETX",
        "ACKED",   "IN",           "HANDLER_BEGIN", "HANDLER_END", "REPLY_QUEUED", "DONE",
        "PKT_OUT", "PKT_IN",       "PKT_DROP"};
    std::vector<std::string> o;
    for (const TraceEvent& e : ev) {
      o.push_back(k[static_cast<std::uint32_t>(code_of(e))]);
    }
    return o;
  }
};

/// A configuration that traces into s with the groups of mask.
Config Traced(Seen& s, TraceMask mask) {
  Config c = MakeConfig();
  c.trace = &Seen::Hook;
  c.trace_ctx = &s;
  c.trace_mask = mask;
  return c;
}

using Names = std::vector<std::string>;

TEST(CppTrace, ADefaultConfigHasNoHookAndTheDefaultGroups) {
  const Config c;
  EXPECT_TRUE(c.trace == nullptr);
  EXPECT_TRUE(c.trace_ctx == nullptr);
  EXPECT_TRUE(c.trace_mask == TraceMask::Default);
  static_assert(static_cast<std::uint32_t>(TraceCode::PktDrop) == 14U);
  static_assert(static_cast<std::uint32_t>(TraceMask::All) == 15U);
  static_assert(sizeof(TraceEvent) == sizeof(tpp_link_trace));
}

TEST(CppTrace, AServedCallGivesTheEventsOfTheCoreAtBothEnds) {
  Seen sa, sb;
  Pair<> p(Traced(sa, TraceMask::Default), Traced(sb, TraceMask::Default));
  Node a, b;
  b.how = How::GiveUp;
  ASSERT_TRUE(p.Open());
  sa.ev.clear(), sb.ev.clear();
  (void)p.b.serve(kAskB, b.Handler());
  const auto c = p.a.call(kAskB, Interval{1}, 500, Done{&a}, p.now);
  ASSERT_TRUE(c);
  p.Run(5);
  ASSERT_EQ(a.ended.size(), 1U);
  EXPECT_TRUE(a.ended[0] == Rpc::Ok);
  EXPECT_EQ(sa.Codes(), (Names{"START", "FIRST_OUT", "ACKED", "IN", "DONE"}));
  EXPECT_EQ(sb.Codes(), (Names{"IN", "HANDLER_BEGIN", "REPLY_QUEUED", "HANDLER_END",
                               "FIRST_OUT", "ACKED", "DONE"}));
  const TraceEvent& x = sa.ev[0];
  const TraceEvent& y = sb.ev[0];
  EXPECT_EQ(x.id, 33U);
  EXPECT_EQ(x.channel, 2U);
  EXPECT_EQ(x.side, 0U);
  EXPECT_EQ(y.side, 1U);
  EXPECT_EQ(x.call_id, y.call_id);
  EXPECT_EQ(x.my_nonce, y.peer_nonce);  // one key at both ends
  EXPECT_EQ(x.peer_nonce, y.my_nonce);
  EXPECT_TRUE(code_of(sa.ev[4]) == TraceCode::Done);
  EXPECT_EQ(sa.ev[4].status, 0U);
}

TEST(CppTrace, MaskNoneAndNoHookGiveNoEvent) {
  Seen sa, sb;
  Pair<> p(Traced(sa, TraceMask::None), Traced(sb, TraceMask::None));
  Node a, b;
  b.how = How::GiveUp;
  ASSERT_TRUE(p.Open());
  (void)p.b.serve(kAskB, b.Handler());
  const auto ca = p.a.call(kAskB, Interval{1}, 500, Done{&a},
                           p.now);  // the Call is kept: dropping it cancels the call
  ASSERT_TRUE(ca);
  p.Run(5);
  EXPECT_TRUE(sa.ev.empty() && sb.ev.empty());
  ASSERT_EQ(a.ended.size(), 1U);
  Pair<> q;  // the default configuration: no hook
  Node c, d;
  d.how = How::GiveUp;
  ASSERT_TRUE(q.Open());
  (void)q.b.serve(kAskB, d.Handler());
  const auto cq = q.a.call(kAskB, Interval{1}, 500, Done{&c}, q.now);
  ASSERT_TRUE(cq);
  q.Run(5);
  ASSERT_EQ(c.ended.size(), 1U);
}

TEST(CppTrace, PacketEventsAreInStepWithThePort) {
  Seen sa, sb;
  Pair<> p(Traced(sa, TraceMask::All), Traced(sb, TraceMask::All));
  ASSERT_TRUE(p.Open());
  std::uint32_t out = 0, in = 0;
  for (const Seen* s : {&sa, &sb}) {
    for (const TraceEvent& e : s->ev) {
      out += code_of(e) == TraceCode::PktOut ? 1U : 0U;
      in += code_of(e) == TraceCode::PktIn ? 1U : 0U;
    }
  }
  EXPECT_EQ(out, static_cast<std::uint32_t>(p.pa.sent + p.pb.sent));
  EXPECT_EQ(in, out);
}

TEST(CppTrace, ACallIntoTheLinkFromTheHookAnswersBadState) {
  Seen sa;
  Pair<> p(Traced(sa, TraceMask::Default), MakeConfig());
  Node a, b;
  b.how = How::GiveUp;
  ASSERT_TRUE(p.Open());
  (void)p.b.serve(kAskB, b.Handler());
  sa.pair = &p;
  sa.inside = [](Seen& s, const TraceEvent& e) {
    if (code_of(e) != TraceCode::Start) {
      return;
    }
    Node n;
    const auto r = s.pair->a.call(kAskB, Interval{2}, 500, Done{&n}, s.pair->now);
    s.inner = r ? Status::Ok : r.status();
  };
  const auto ca = p.a.call(kAskB, Interval{1}, 500, Done{&a}, p.now);
  ASSERT_TRUE(ca);
  p.Run(5);
  EXPECT_ST(sa.inner, BadState);
  ASSERT_EQ(a.ended.size(), 1U);  // the call went on
  EXPECT_TRUE(a.ended[0] == Rpc::Ok);
}

TEST(CppTrace, TheLinkKeepsStateForTheHookOnlyWithTheOption) {
  static_assert(std::is_empty_v<TraceHook> == (TPP_LINK_TRACE == 0));
  static_assert(sizeof(TraceHook) == (TPP_LINK_TRACE != 0 ? 2 * sizeof(void*) : 1));
}

}  // namespace
}  // namespace tpp_test
