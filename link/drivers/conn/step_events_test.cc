// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/step_events_test.cc The events hook in tpp_link_conn_step
 * (api.md section 7.1), with the scripted driver of hooks_script.h: UP, DOWN, UNIT, their
 * order with units, the nonce, at most 16 rounds per step. @ingroup link_conn */
#include "gtest/gtest.h"
#include "link/drivers/conn/hooks_script.h"

namespace {

using namespace hooks_test;  // NOLINT: the test names of the scripted driver

TEST(ConnHooks,
     WithEventsTheFirstStepStartsNothingAndUpStartsTheHandshakeWithTheUnitSize) {
  Rig rig(&kBoth);
  std::uint64_t next = 0;
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 100, &next), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(rig.script.nonce_calls, 0U);
  EXPECT_TRUE(rig.script.sent.empty());
  EXPECT_GT(rig.script.event_calls, 0);
  EXPECT_EQ(next, TPP_LINK_NO_DEADLINE);  // nothing to wait for but an event
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 101, &next), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(rig.Mtu(), 100U);  // the unit size of the event, not the configuration's
  EXPECT_EQ(rig.script.nonce_calls, 1U);
  ASSERT_FALSE(rig.script.sent.empty());  // the HELLO left in the same step
  EXPECT_EQ(HelloNonce(rig.script.sent[0]), 1000U);
  EXPECT_NE(next, 101U);
}

TEST(ConnHooks, DownAndALaterUpStartANewAttemptWithANewNonce) {
  Rig rig(&kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 10, nullptr), TPP_LINK_OK);
  ASSERT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  const std::uint32_t first = HelloNonce(rig.script.sent.back());
  rig.script.sent.clear();
  rig.script.Event(TPP_LINK_CONN_DOWN);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 20, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(rig.script.sent.empty());  // nothing goes out while down
  rig.script.Event(TPP_LINK_CONN_UP, 150);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 30, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(rig.Mtu(), 150U);
  ASSERT_FALSE(rig.script.sent.empty());
  const std::uint32_t second = HelloNonce(rig.script.sent.back());
  EXPECT_NE(first, 0U);
  EXPECT_NE(second, 0U);
  EXPECT_NE(first, second);
  EXPECT_EQ(rig.script.nonce_calls, 2U);
}

TEST(ConnHooks, UnitReachesTheLinkBeforeAndAfterUp) {
  Rig rig(&kBoth);
  rig.script.Event(TPP_LINK_CONN_UNIT, 60);  // while down
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 1, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.Mtu(), 60U);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Event(TPP_LINK_CONN_UNIT, 200);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 2, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.Mtu(), 200U);
  rig.script.Event(TPP_LINK_CONN_UNIT, 30);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 3, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.Mtu(), 30U);
  rig.script.Event(TPP_LINK_CONN_UNIT,
                   5);  // below the least: the link refuses, and the step says so
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 4, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(rig.Mtu(), 30U);
}

TEST(ConnHooks, AtMostSixteenRoundsPerStepThenNextIsNow) {
  Rig rig(&kBoth);
  for (int i = 0; i < 40; ++i) {
    rig.script.Event(TPP_LINK_CONN_UNIT, 40U + static_cast<std::uint32_t>(i));
  }
  std::uint64_t next = 0;
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 700, &next), TPP_LINK_OK);
  EXPECT_EQ(rig.script.queue.size(), 24U);  // 16 events taken
  EXPECT_EQ(rig.Mtu(), 55U);
  EXPECT_EQ(next, 700U);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 701, &next), TPP_LINK_OK);
  EXPECT_EQ(rig.script.queue.size(), 8U);
  EXPECT_EQ(next, 701U);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 702, &next), TPP_LINK_OK);
  EXPECT_TRUE(rig.script.queue.empty());
  EXPECT_EQ(rig.Mtu(), 79U);
  EXPECT_EQ(next, TPP_LINK_NO_DEADLINE);  // all taken: no more rounds
}

TEST(ConnHooks, AUnitQueuedBeforeADownIsReceivedBeforeIt) {
  Rig rig(&kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Rx(Unit(30, 0x11));
  rig.script.Rx(Unit(30, 0x22));
  rig.script.Event(TPP_LINK_CONN_DOWN);
  rig.script.Rx(Unit(30, 0x33));  // after the DOWN: received in a later round of the same
                                  // step, still after it
  (void)tpp_link_conn_step(
      &rig.conn, 5, nullptr);  // the units are no valid packets: the core may say so
  const std::vector<std::string> want = {"up", "rx", "rx", "down", "rx"};
  EXPECT_EQ(rig.script.log, want);
  EXPECT_TRUE(rig.script.queue.empty());
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
}

TEST(ConnHooks, AnUpWithoutANonceStaysForTheNextStepAndLeavesTheLinkAlone) {
  Rig rig(&kBoth);
  rig.script.nonce_value = 0;  // the source has no value
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Event(TPP_LINK_CONN_UNIT, 60);
  std::uint64_t next = 0;
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 50, &next), TPP_LINK_E_IO);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(rig.Mtu(), 244U);  // untouched
  EXPECT_EQ(next, 150U);
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 150, nullptr), TPP_LINK_E_IO);  // asks again
  EXPECT_EQ(rig.script.queue.size(), 1U);  // the UNIT behind it waits
  rig.script.nonce_value = 77;
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 250, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(rig.Mtu(), 60U);  // the kept UP (100), then the UNIT
  ASSERT_FALSE(rig.script.sent.empty());
  EXPECT_EQ(HelloNonce(rig.script.sent[0]), 77U);
  EXPECT_TRUE(rig.script.queue.empty());
}

TEST(ConnHooks, AConnWithNoSourceRefusesAnUpAndKeepsIt) {
  Rig rig(&kBoth);
  rig.conn.nonce = nullptr;
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 1, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(rig.script.sent.empty());
  rig.conn.nonce = Source;
  rig.conn.nonce_user = &rig.script;
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 2, nullptr), TPP_LINK_OK);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
}

TEST(ConnHooks, AFailingHookIsReturnedAndThePumpStillRuns) {
  Rig rig(&kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  ASSERT_EQ(tpp_link_conn_step(&rig.conn, 1, nullptr), TPP_LINK_OK);
  rig.script.event_error = TPP_LINK_E_IO;
  const std::size_t before = rig.script.sent.size();
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 2000, nullptr), TPP_LINK_E_IO);
  EXPECT_GT(rig.script.sent.size(), before);  // the timers ran: the HELLO repeats
  rig.script.event_error = 0;
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 2001, nullptr), TPP_LINK_OK);
}

TEST(ConnHooks, AnUnknownEventKindIsRefusedAndTheNextOnesStillRun) {
  Rig rig(&kBoth);
  rig.script.Event(99, 1);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 1, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  rig.script.Event(TPP_LINK_CONN_UP, 0);  // an UP without a unit size
  EXPECT_EQ(tpp_link_conn_step(&rig.conn, 2, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
