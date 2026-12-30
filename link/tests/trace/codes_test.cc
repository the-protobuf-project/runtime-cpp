// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/codes_test.cc Each of the fourteen codes of
 * docs/tracing-events.md is given by the core: one run with every group on, a lost first
 * packet, a unit that does not parse and a session that ends. @ingroup link_tests */
#include <set>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"

namespace tpp_test {
namespace {

TEST(TraceCodes, AllFourteenCodesAreSeenAndNoOtherOne) {
  Pair p(TPP_LINK_TRACE_ALL, true, 100, 3);
  ASSERT_TRUE(p.Open(true));  // SESSION_OPEN, PKT_OUT, PKT_IN
  const int opened = p.sent;
  p.drop = [opened](char from, int n) { return from == 'A' && n == opened + 1; };
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(2, 33, 5000, p.now, &id),
            TPP_LINK_OK);  // START, FIRST_OUT; the first packet is lost: RETX
  p.Settle();
  p.Run(101);
  ASSERT_EQ(p.b.Reply(id, p.now),
            TPP_LINK_OK);  // IN, HANDLER_BEGIN, HANDLER_END, REPLY_QUEUED, ACKED, DONE
  p.Settle();
  const std::uint8_t junk[5] = {1, 2, 3, 4, 5};
  (void)tpp_link_receive(p.b.l(), junk, 5, p.now);                  // PKT_DROP
  ASSERT_EQ(tpp_link_transport_down(p.a.l(), p.now), TPP_LINK_OK);  // SESSION_LOST
  std::set<std::uint32_t> seen;
  for (const Log* l : {&p.a.log, &p.b.log}) {
    for (const tpp_link_trace& e : l->ev) {
      seen.insert(e.code);
    }
  }
  std::set<std::uint32_t> all;
  for (std::uint32_t c = TPP_LINK_TR_SESSION_OPEN; c <= TPP_LINK_TR_PKT_DROP; ++c) {
    all.insert(c);
  }
  EXPECT_EQ(seen, all);
  EXPECT_EQ(all.size(), 14U);
}

}  // namespace
}  // namespace tpp_test
