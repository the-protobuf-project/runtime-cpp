// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/now_ms_test.cc functions.h (ABI 1.2): tpp_link_now_ms reads the
 * last time given, and 0 after deinit; the rest of its tests is tests/calls/now_test.cc.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"

namespace {

using tpp_test::Link;

TEST(NowMs, ReadsTheLastTimeAndZeroAfterDeinit) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  EXPECT_EQ(tpp_link_now_ms(l), 0U);
  EXPECT_EQ(tpp_link_now_ms(nullptr), 0U);
  EXPECT_EQ(tpp_link_tick(l, 42), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(l), 42U);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(l),
            0U);  // the handle is stale: it reads like a link that was never entered
}

}  // namespace
