// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/now_test.cc tpp_link_now_ms (ABI 1.2): the time of the entry
 * point in progress, seen from inside a callback and from outside. The clock never goes
 * back (spec.md section 1). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "two_links.h"

namespace tpp_test {
namespace {

TEST(NowMs, ANullLinkAndALinkThatWasNeverEnteredReadZero) {
  EXPECT_EQ(tpp_link_now_ms(nullptr), 0U);
  TwoLinks w;
  EXPECT_EQ(tpp_link_now_ms(w.a.l()), 0U);
}

TEST(NowMs, TheHandlerOfARequestSeesTheTimeOfTheReceiveThatDeliveredIt) {
  TwoLinks w;
  ASSERT_TRUE(w.Open());
  std::uint32_t id = 0;
  w.now = 1234;
  ASSERT_EQ(w.a.Call(2, 32, 500, w.now, &id), TPP_LINK_OK);
  w.Settle();  // the wire hands the REQUEST to B with now = 1234
  ASSERT_EQ(w.b.clock_in_handler.size(), 1U);
  EXPECT_EQ(w.b.clock_in_handler[0], 1234U);
  EXPECT_EQ(tpp_link_now_ms(w.b.l()), 1234U)
      << "outside a callback it is the time of the last entry point";
  w.now = 5000;
  ASSERT_EQ(w.a.Call(2, 32, 500, w.now, &id), TPP_LINK_OK);
  w.Settle();
  ASSERT_EQ(w.b.clock_in_handler.size(), 2U);
  EXPECT_EQ(w.b.clock_in_handler[1], 5000U);
}

TEST(NowMs, TheTimeIsTheCallersFull64BitsAndNeverGoesBack) {
  TwoLinks w;
  ASSERT_TRUE(w.Open());
  const std::uint64_t big = 0x100000000ULL + 77U;  // past 2^32: the high word is kept
  EXPECT_EQ(tpp_link_tick(w.a.l(), big), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(w.a.l()), big);
  EXPECT_EQ(tpp_link_tick(w.a.l(), big - 5U), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(w.a.l()), big) << "a smaller time reads as the last one";
}

}  // namespace
}  // namespace tpp_test
