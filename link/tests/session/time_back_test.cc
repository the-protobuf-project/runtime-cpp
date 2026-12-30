// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/time_back_test.cc Time never goes back (spec.md section 1,
 * api.md section 2): a now_ms smaller than the last one given is taken as the last one.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint64_t kNoDeadline = TPP_LINK_NO_DEADLINE;

// The HELLO taken with a clock that went back counts from the last time, not from the
// smaller one.
TEST(TimeBack, ASmallerTimeIsTakenAsTheLastOne) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1500;
  ASSERT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), kNoDeadline)
      << "the repeat is due and its HELLO waits";
  r.now = 100;  // back by 1400 ms
  ASSERT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Hello(kMine, 0)) << "taken at 100, which counts as 1500";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U + 1000U);
}

// The comparison is on the 64-bit time: a time that is smaller by 2^32 ms is smaller too,
// and is not read as a wrapped 32-bit time.
TEST(TimeBack, ASmallerTimeBelowTwoToThe32IsTakenAsTheLastOneToo) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  const std::uint64_t far = 4294967296ULL + 1500ULL;
  r.now = far;
  ASSERT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  r.now = 1500;
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), far + 1000U);
}

// A time that does not go back is unchanged by this rule: the same time again and a later
// one.
TEST(TimeBack, TheSameTimeAndALaterTimeAreUsedAsGiven) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  r.now = 1499;
  EXPECT_TRUE(r.Take().empty());
  r.now = 1499;
  EXPECT_TRUE(r.Take().empty());
  r.now = 1500;
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 2500U);
}

}  // namespace
