// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover_critical_test.cc The lock variant of the hand-over
 * queue (a computer, with the test double of critical_host.h): every call of the queue
 * leaves the critical section as often as it enters it, never nests one section in
 * another, and holds a section for a few words only. @ingroup link_shared */
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/shared/critical.h"
#include "link/drivers/shared/critical_host.h"
#include "link/drivers/shared/handover.h"
#include "tpp/link.h"

static_assert(TPP_LINK_LOCKED == 1, "this test is for the lock variant");

namespace {

/// The counters of the host's critical sections.
tpp_link_critical_stats Stats() {
  tpp_link_critical_stats s = {};
  tpp_link_critical_host_stats(&s);
  return s;
}

// Every enter has its leave, none is nested, none was out of order.
void ExpectBalanced(const char* what) {
  const tpp_link_critical_stats s = Stats();
  EXPECT_EQ(s.enters, s.leaves) << what;
  EXPECT_EQ(s.violations, 0U) << what;
  EXPECT_LE(s.max_depth, 1U) << what;
}

/// The fixture: a handover queue of 4 slots of 8 bytes, with the counters of the critical
/// sections reset.
class Locked : public testing::Test {
 protected:
  Locked() : mem_((tpp_link_handover_memory_size(4, 8) + 7) / 8) {
    tpp_link_critical_host_reset();
  }
  void Make() {
    ASSERT_EQ(tpp_link_handover_init(&q_, mem_.data(),
                                     static_cast<std::uint32_t>(mem_.size() * 8), 4, 8),
              TPP_LINK_OK);
  }
  std::vector<std::uint64_t> mem_;
  tpp_link_handover q_ = {};
};

TEST_F(Locked, InitPutGetAndFullAreBalanced) {
  Make();
  ExpectBalanced("init");
  const std::uint32_t before = Stats().enters;
  std::uint32_t v = 7, len = 0;
  for (int i = 0; i < 4; ++i) {
    ASSERT_EQ(tpp_link_handover_put(&q_, &v, sizeof v), TPP_LINK_OK);
  }
  EXPECT_EQ(tpp_link_handover_put(&q_, &v, sizeof v), TPP_LINK_E_WOULD_BLOCK);
  for (int i = 0; i < 4; ++i) {
    ASSERT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
    EXPECT_EQ(len, sizeof v);
  }
  ASSERT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
  EXPECT_GT(Stats().enters, before);  // the lock variant does use the section
  ExpectBalanced("put, full, get, empty");
}

TEST_F(Locked, RefusalsAreBalanced) {
  tpp_link_handover unmade = {};
  std::uint32_t v = 1, len = 0;
  EXPECT_EQ(tpp_link_handover_put(&unmade, &v, sizeof v), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_handover_get(&unmade, &v, sizeof v, &len), TPP_LINK_E_BAD_STATE);
  Make();
  EXPECT_EQ(tpp_link_handover_put(&q_, nullptr, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put(&q_, &v, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put(&q_, &v, 9), TPP_LINK_E_INVALID_ARGUMENT);
  ASSERT_EQ(tpp_link_handover_put(&q_, &v, sizeof v), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_handover_get(&q_, &v, 2, &len),
            TPP_LINK_E_BUFFER_TOO_SMALL);  // the record stays
  EXPECT_EQ(len, sizeof v);
  ASSERT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
  EXPECT_EQ(len, sizeof v);
  ExpectBalanced("refusals");
}

// The section is held for a few words: a put takes it a handful of times at most (the
// tail, the slot, the claim, the publish), a get twice, and an empty get once.
TEST_F(Locked, ASectionIsShortAndFewPerCall) {
  Make();
  std::uint32_t v = 1, len = 0;
  tpp_link_critical_host_reset();
  ASSERT_EQ(tpp_link_handover_put(&q_, &v, sizeof v), TPP_LINK_OK);
  EXPECT_LE(Stats().enters, 3U);  // the guess of the tail is a plain read; the slot, the
                                  // claim and the publish are three sections
  tpp_link_critical_host_reset();
  ASSERT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
  EXPECT_LE(Stats().enters, 2U);
  tpp_link_critical_host_reset();
  ASSERT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
  EXPECT_EQ(Stats().enters, 1U);
  ExpectBalanced("counts");
}

// The double itself: a leave with no enter, and one with the wrong token, are seen.
TEST_F(Locked, TheDoubleSeesAWrongLeave) {
  tpp_link_critical_host_reset();
  tpp_link_critical_leave(0);
  EXPECT_EQ(Stats().violations, 1U);
  tpp_link_critical_host_reset();
  const std::uint32_t outer = tpp_link_critical_enter(),
                      inner = tpp_link_critical_enter();
  EXPECT_EQ(Stats().max_depth, 2U);
  tpp_link_critical_leave(outer);  // out of order
  tpp_link_critical_leave(inner);
  EXPECT_GE(Stats().violations, 1U);
  tpp_link_critical_host_reset();
}

}  // namespace
