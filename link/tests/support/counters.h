// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/support/counters.h Counter assertions that follow the build option
 * TPP_LINK_COUNTERS: with 0 the core keeps no counters and tpp_link_get_counters returns
 * TPP_LINK_E_UNSUPPORTED (api.md), so a test cannot read them. Every other assertion of a
 * test stays active. @ingroup link_tests */
#ifndef TPP_TESTS_COUNTERS_H_
#define TPP_TESTS_COUNTERS_H_

#include "gtest/gtest.h"
#include "tpp/link.h"

#ifndef TPP_LINK_COUNTERS
#error "TPP_LINK_COUNTERS is set by the tpp_link_state target: depend on it"
#endif

namespace tpp_test {

/// True when the core keeps the event counters (TPP_LINK_COUNTERS=1).
constexpr bool kCountersBuilt = TPP_LINK_COUNTERS != 0;

}  // namespace tpp_test

/// EXPECT_COUNT(rig, field, n): EXPECT_EQ(rig.Count(&tpp_link_counters::field), n) when
/// the counters are built, nothing when they are not. A message can be streamed after it,
/// as after EXPECT_EQ. This is the one place where a counter assertion is guarded.
// clang-format off
#define EXPECT_COUNT(rig, field, n) switch (0) case 0: default: if (!::tpp_test::kCountersBuilt) ; else EXPECT_EQ((rig).Count(&tpp_link_counters::field), n)
// clang-format on

/// For a test that is only about counters: skips it with a message when they are built
/// out. Use as the first statement.
// clang-format off
#define TPP_SKIP_WITHOUT_COUNTERS() if (!::tpp_test::kCountersBuilt) GTEST_SKIP() << "built with TPP_LINK_COUNTERS=0"
// clang-format on

#endif  // TPP_TESTS_COUNTERS_H_
