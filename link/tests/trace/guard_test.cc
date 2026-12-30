// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/guard_test.cc The hook runs in the in-callback state
 * (docs/tracing-hooks.md rule 2, docs/tracing-tests.md T3): every call into the link from
 * it answers BAD_STATE, the core is not damaged, and the next event still comes. A hook
 * that does nothing is also what the rule of no payload (T5) reads: see payload_test.cc.
 * @ingroup link_tests */
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"

namespace tpp_test {
namespace {

constexpr std::uint32_t kCh = 2, kMethod = 33;

/// What each entry point of the link answered when the hook called it.
std::vector<std::int32_t> CallIntoTheLink(Side& s, std::uint64_t now) {
  std::uint8_t unit[300] = {0};
  std::uint32_t n = 0, id = 0;
  std::vector<std::int32_t> r;
  r.push_back(tpp_link_tick(s.l(), now));
  r.push_back(tpp_link_receive(s.l(), unit, 4, now));
  r.push_back(tpp_link_poll_send(s.l(), unit, sizeof unit, &n, now));
  r.push_back(s.Call(kCh, kMethod, 1000, now, &id));
  r.push_back(s.Publish(1, kMethod, true, now));
  r.push_back(tpp_link_cancel(s.l(), 1, now));
  r.push_back(s.Reply(1, now));
  r.push_back(tpp_link_send_item(s.l(), 1, unit, 2, now));
  r.push_back(tpp_link_end(s.l(), 1, now));
  r.push_back(tpp_link_close(s.l(), 0, now));
  r.push_back(tpp_link_transport_down(s.l(), now));
  r.push_back(tpp_link_set_mtu(s.l(), 20, now));
  return r;
}

TEST(TraceGuard, EveryEntryPointFromTheHookAnswersBadStateAndTheNextEventStillComes) {
  Pair p;
  ASSERT_TRUE(p.Open());
  std::vector<std::vector<std::int32_t>> answers;
  p.a.log.inside = [&](const tpp_link_trace&) {
    answers.push_back(CallIntoTheLink(p.a, p.now));
  };
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.a.log.Lines(true),
            (std::vector<std::string>{
                "START", "FIRST_OUT", "ACKED", "IN",
                "DONE"}));  // the same five events as without the calls from the hook
  ASSERT_EQ(answers.size(), 5U);  // one round of calls inside each hook
  for (const std::vector<std::int32_t>& round : answers) {
    for (const std::int32_t rc : round) {
      EXPECT_EQ(rc, TPP_LINK_E_BAD_STATE);
    }
  }
  EXPECT_EQ(p.a.results,
            (std::vector<std::uint32_t>{
                0}));  // the call ended OK: nothing from the hook reached the core
  EXPECT_EQ(tpp_link_get_state(p.a.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  for (std::size_t i = 1; i < p.a.log.ev.size(); ++i) {
    EXPECT_EQ(p.a.log.ev[i].n, p.a.log.ev[i - 1].n + 1);
  }
}

TEST(TraceGuard, TheHookOfTheCalleeIsGuardedToo) {
  Pair p;
  p.b.serve = Serve::kInside;
  ASSERT_TRUE(p.Open());
  bool seen = false;
  p.b.log.inside = [&](const tpp_link_trace& e) {
    if (e.code != TPP_LINK_TR_HANDLER_BEGIN) {
      return;
    }
    seen = true;
    for (const std::int32_t rc : CallIntoTheLink(p.b, p.now)) {
      EXPECT_EQ(rc, TPP_LINK_E_BAD_STATE);
    }
  };
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 1000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  EXPECT_TRUE(seen);
  EXPECT_EQ(p.b.log.Lines(true),
            (std::vector<std::string>{
                "IN", "HANDLER_BEGIN", "REPLY_QUEUED", "HANDLER_END", "FIRST_OUT",
                "ACKED", "DONE"}));  // the reply inside the handler still went
  EXPECT_EQ(p.a.results, (std::vector<std::uint32_t>{0}));
}

}  // namespace
}  // namespace tpp_test
