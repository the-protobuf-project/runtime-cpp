// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/events_test.cc The events hook in Connection::pump (api.md
 * section 7.1), case by case as step_events_test.cc has it for tpp_link_conn_step, over
 * the scripted driver of cpp_script.h. The pump has no result to carry an error: what the
 * C step returns shows here as the state of the link and as what is left in the queue.
 * @ingroup link_conn */
#include "gtest/gtest.h"
#include "link/drivers/conn/cpp_script.h"

namespace {

using namespace events_cpp;  // NOLINT: the names of the scripted driver
using tpp::link::State;

TEST(ConnEvents,
     WithEventsTheFirstPumpStartsNothingAndUpStartsTheHandshakeWithTheUnitSize) {
  Device rig(0, &kBoth);
  EXPECT_EQ(rig.conn.pump(100),
            TPP_LINK_NO_DEADLINE);  // nothing to wait for but an event
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_EQ(g_source[0].calls, 0U);
  EXPECT_TRUE(rig.script.sent.empty());
  EXPECT_GT(rig.script.event_calls, 0);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  const std::uint64_t next = rig.conn.pump(101);
  EXPECT_TRUE(rig.State() == State::Hello);
  EXPECT_EQ(rig.Mtu(), 100U);  // the unit size of the event, not the configuration's
  EXPECT_EQ(g_source[0].calls, 1U);
  ASSERT_FALSE(rig.script.sent.empty());             // the HELLO left in the same call
  EXPECT_EQ(HelloNonce(rig.script.sent[0]), 1000U);  // the source's value as it is
  EXPECT_NE(next, 101U);
}

TEST(ConnEvents, DownAndALaterUpStartANewAttemptWithANewNonce) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.conn.pump(10);
  ASSERT_TRUE(rig.State() == State::Hello);
  const std::uint32_t first = rig.Hello();
  rig.script.sent.clear();
  rig.script.Event(TPP_LINK_CONN_DOWN);
  rig.conn.pump(20);
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_TRUE(rig.script.sent.empty());  // nothing goes out while down
  rig.script.Event(TPP_LINK_CONN_UP, 150);
  rig.conn.pump(30);
  EXPECT_TRUE(rig.State() == State::Hello);
  EXPECT_EQ(rig.Mtu(), 150U);
  ASSERT_FALSE(rig.script.sent.empty());
  EXPECT_NE(first, 0U);
  EXPECT_NE(rig.Hello(), 0U);
  EXPECT_NE(first, rig.Hello());
  EXPECT_EQ(g_source[0].calls, 2U);
}

TEST(ConnEvents, UnitReachesTheLinkBeforeAndAfterUp) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UNIT, 60);  // while down
  rig.conn.pump(1);
  EXPECT_EQ(rig.Mtu(), 60U);
  EXPECT_TRUE(rig.State() == State::Closed);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Event(TPP_LINK_CONN_UNIT, 200);
  rig.conn.pump(2);
  EXPECT_EQ(rig.Mtu(), 200U);
  rig.script.Event(TPP_LINK_CONN_UNIT, 30);
  rig.conn.pump(3);
  EXPECT_EQ(rig.Mtu(), 30U);
  rig.script.Event(TPP_LINK_CONN_UNIT, 5);  // below the least: the link refuses (the C
                                            // step returns the error; the pump has none)
  rig.conn.pump(4);
  EXPECT_EQ(rig.Mtu(), 30U);
}

TEST(ConnEvents, AtMostSixteenRoundsPerPumpThenNextIsNow) {
  Device rig(0, &kBoth);
  for (int i = 0; i < 40; ++i) {
    rig.script.Event(TPP_LINK_CONN_UNIT, 40U + static_cast<std::uint32_t>(i));
  }
  EXPECT_EQ(rig.conn.pump(700), 700U);
  EXPECT_EQ(rig.script.queue.size(), 24U);  // 16 events taken
  EXPECT_EQ(rig.Mtu(), 55U);
  EXPECT_EQ(rig.conn.pump(701), 701U);
  EXPECT_EQ(rig.script.queue.size(), 8U);
  EXPECT_NE(rig.conn.pump(702), 702U);
  EXPECT_TRUE(rig.script.queue.empty());
  EXPECT_EQ(rig.Mtu(), 79U);
  EXPECT_EQ(rig.conn.pump(703), TPP_LINK_NO_DEADLINE);  // all taken: no more rounds
}

TEST(ConnEvents, AUnitQueuedBeforeADownIsReceivedBeforeIt) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Rx(Unit(30, 0x11));
  rig.script.Rx(Unit(30, 0x22));
  rig.script.Event(TPP_LINK_CONN_DOWN);
  rig.script.Rx(Unit(30, 0x33));  // after the DOWN: received in a later round of the same
                                  // call, still after it
  rig.conn.pump(5);  // the units are no valid packets: the core may say so, and the pump
                     // has nothing to tell
  const std::vector<std::string> want = {"up", "rx", "rx", "down", "rx"};
  EXPECT_EQ(rig.script.log, want);
  EXPECT_TRUE(rig.script.queue.empty());
  EXPECT_TRUE(rig.State() == State::Closed);
}

TEST(ConnEvents, AnUpWithoutANonceStaysForTheNextPumpAndLeavesTheLinkAlone) {
  Device rig(0, &kBoth);
  g_source[0].value = 0;  // the source has no value
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.script.Event(TPP_LINK_CONN_UNIT, 60);
  EXPECT_EQ(rig.conn.pump(50), 150U);  // comes back in 100 ms
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_EQ(rig.Mtu(), 244U);              // untouched
  EXPECT_EQ(rig.conn.pump(150), 250U);     // asks again
  EXPECT_EQ(rig.script.queue.size(), 1U);  // the UNIT behind it waits
  g_source[0].value = 77;
  rig.conn.pump(250);
  EXPECT_TRUE(rig.State() == State::Hello);
  EXPECT_EQ(rig.Mtu(), 60U);  // the kept UP (100), then the UNIT
  ASSERT_FALSE(rig.script.sent.empty());
  EXPECT_EQ(HelloNonce(rig.script.sent[0]), 77U);
  EXPECT_TRUE(rig.script.queue.empty());
}

TEST(ConnEvents, AConnWithNoSourceRefusesAnUpAndKeepsIt) {
  Device rig(-1, &kBoth);  // neither the configuration nor the driver gave one: nothing
                           // is made up, never the weak mix of LinkBase::pump
  EXPECT_EQ(rig.storage.conn().nonce, nullptr);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  EXPECT_EQ(rig.conn.pump(1), 101U);
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_TRUE(rig.script.sent.empty());
  EXPECT_EQ(rig.storage.conn().pending_unit, 100U);
  rig.storage.conn().nonce = Source;
  rig.storage.conn().nonce_user = &rig.script;
  rig.conn.pump(2);
  EXPECT_TRUE(rig.State() == State::Hello);
}

TEST(ConnEvents, AFailingHookIsNoEventAndThePumpStillRuns) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.conn.pump(1);
  ASSERT_TRUE(rig.State() == State::Hello);
  rig.script.event_error = TPP_LINK_E_IO;
  const std::size_t before = rig.script.sent.size();
  rig.conn.pump(2000);
  EXPECT_GT(rig.script.sent.size(), before);  // the timers ran: the HELLO repeats
  rig.script.event_error = 0;
  rig.script.Event(TPP_LINK_CONN_DOWN);
  rig.conn.pump(2001);
  EXPECT_TRUE(rig.State() == State::Closed);
}

TEST(ConnEvents, AnUnknownEventKindIsIgnoredAndTheNextOnesStillRun) {
  Device rig(0, &kBoth);
  rig.script.Event(99, 1);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.conn.pump(1);
  EXPECT_TRUE(rig.State() == State::Hello);
  rig.script.Event(TPP_LINK_CONN_DOWN);
  rig.conn.pump(2);
  rig.script.Event(TPP_LINK_CONN_UP,
                   0);  // an UP without a unit size: refused before it asks for a nonce
  rig.conn.pump(3);
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_EQ(g_source[0].calls, 1U);
  EXPECT_EQ(rig.storage.conn().pending_unit, 0U);
}

TEST(ConnEvents, WithoutTheEventsHookEverythingStaysAsItWas) {
  for (const tpp_link_conn_hooks* hooks :
       {static_cast<const tpp_link_conn_hooks*>(nullptr),
        &kWaitOnly}) {  // none, or no events: up at the first pump
    Device rig(0, hooks);
    rig.script.Event(TPP_LINK_CONN_DOWN);  // never asked for
    EXPECT_TRUE(rig.State() == State::Closed);
    rig.conn.pump(500);
    EXPECT_TRUE(rig.State() == State::Hello);
    EXPECT_EQ(rig.script.event_calls, 0);
    ASSERT_FALSE(rig.script.sent.empty());
    EXPECT_EQ(HelloNonce(rig.script.sent[0]),
              1000U);            // the source's first value, as it is
    EXPECT_EQ(rig.Mtu(), 244U);  // the unit size of the facts
    const std::size_t sent = rig.script.sent.size();
    rig.conn.pump(501);
    EXPECT_TRUE(rig.State() == State::Hello);
    EXPECT_EQ(rig.script.sent.size(), sent);  // no second handshake
  }
}

}  // namespace
