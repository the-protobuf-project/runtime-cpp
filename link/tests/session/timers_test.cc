// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/timers_test.cc Timers, ack policy, busy delay and event
 * helpers (spec.md sections 6.5, 7.3, 8.6, 14.1) as far as the core modules reach them.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/state.h"
#include "tpp/link/core/io/schedule/timers.h"

namespace {

using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;

TEST(AckPolicy, BothReliableUsesTheLongSchedule) {
  Rig r;  // BLE: RELIABLE, and the peer's HELLO says RELIABLE too
  std::uint32_t timeout = 0, retries = 0, cap = 0;
  ASSERT_EQ(tpp_link_timers_ack_policy(r.l(), &timeout, &retries, &cap), TPP_LINK_OK);
  EXPECT_EQ(timeout, 400U) << "before the peer is known";
  r.Establish();
  ASSERT_EQ(tpp_link_timers_ack_policy(r.l(), &timeout, &retries, &cap), TPP_LINK_OK);
  EXPECT_EQ(timeout, 2000U);
  EXPECT_EQ(retries, 2U);
  EXPECT_EQ(cap, 8000U);
}

TEST(AckPolicy, AnUnreliableTransportUsesTheShortSchedule) {
  Rig r(tpp_test::kRaw, 24);
  ASSERT_TRUE(r.ok());
  std::uint32_t timeout = 0, retries = 0, cap = 0;
  ASSERT_EQ(tpp_link_timers_ack_policy(r.l(), &timeout, &retries, &cap), TPP_LINK_OK);
  EXPECT_EQ(timeout, 400U);
  EXPECT_EQ(retries, 5U);
  EXPECT_EQ(cap, 3200U);
}

TEST(BusyDelay, StartsAt100AndDoublesToACapOf3200) {
  const std::uint32_t want[] = {100, 200, 400, 800, 1600, 3200, 3200, 3200};
  for (std::uint32_t sends = 1; sends <= 8; ++sends) {
    std::uint32_t d = 0;
    ASSERT_EQ(tpp_link_timers_busy_delay(sends, &d), TPP_LINK_OK);
    EXPECT_EQ(d, want[sends - 1U]) << sends;
  }
  std::uint32_t d = 0;
  EXPECT_EQ(tpp_link_timers_busy_delay(1000000U, &d), TPP_LINK_OK);
  EXPECT_EQ(d, 3200U);
}

TEST(Deadline, NoTimerMeansNoDeadlineAndTheHelloTimerIsTheOnlyOneInHello) {
  Rig r;
  EXPECT_EQ(tpp_link_next_deadline(r.l()),
            static_cast<std::uint64_t>(TPP_LINK_NO_DEADLINE));
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now + 500U);
}

TEST(Deadline, TheClockMayWrapTheLow32Bits) {
  Rig r;
  r.now = 0xFFFFFF00ULL;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now + 500U);
  r.now += 499;
  EXPECT_TRUE(r.Take().empty());
  r.now += 1;  // crosses 2^32
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
}

TEST(Events, LossIsRaisedOnceAndTheFirstCauseWins) {
  Rig r;
  r.Establish();
  while (!r.Take().empty()) {}
  EXPECT_EQ(tpp_link_ev_request_loss(r.l(), TPP_LINK_LOST_CLOSE), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_ev_request_loss(r.l(), TPP_LINK_LOST_RETRIES), TPP_LINK_OK);
  r.nonces = {0x31313131U};
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  ASSERT_EQ(r.Events(TPP_LINK_EV_LOST), 1U);
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_CLOSE);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.Take(), Hello(0x31313131U, 0));
}

TEST(Events, TheNonceSourceIsAskedOnDemand) {
  Rig r;
  std::uint32_t n = 1;
  r.nonces = {0x0A0B0C0DU};
  EXPECT_EQ(tpp_link_ev_nonce(r.l(), &n), TPP_LINK_OK);
  EXPECT_EQ(n, 0x0A0B0C0DU);
  EXPECT_EQ(tpp_link_ev_nonce(r.l(), nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
