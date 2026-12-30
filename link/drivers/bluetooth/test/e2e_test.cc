// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/e2e_test.cc Two links end to end through the fake
 * stack: a publish with acknowledgement and a call both ways, with the stack's report
 * immediate, delayed, refused once or often (WOULD_BLOCK) and failing; the unit size that
 * grows during a message and one that shrinks below it. @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/duo.h"

namespace {

using btfake::Bytes;
using bttest::Duo;

/// The tests of two links talking end to end over the fake stack.
class EndToEnd : public bttest::BtTest {
 protected:
  // A publish with acknowledgement and a call, each way: true when all four finished with
  // the status 0 and the right bytes.
  bool Conversation(Duo& d, std::uint8_t tag) {
    int p1 = -1, p2 = -1, c1 = -1, c2 = -1;
    Bytes r1, r2;
    const Bytes up = bttest::Unit(90, tag),
                down = bttest::Unit(70, static_cast<std::uint8_t>(tag + 1));
    d.central.Publish(1, 32, up, true, &p1);
    d.peripheral.Publish(1, 32, down, true, &p2);
    bool done = d.Run([&] { return p1 == 0 && p2 == 0; }, 8000);
    if (done) {
      EXPECT_EQ(d.central.Call(1, 33, up, &c1, &r1), TPP_LINK_OK);
      EXPECT_EQ(d.peripheral.Call(1, 33, down, &c2, &r2), TPP_LINK_OK);
      done = d.Run([&] { return c1 == 0 && c2 == 0; }, 8000);
    }
    const Bytes back1(up.rbegin(), up.rend()), back2(down.rbegin(), down.rend());
    if (!done) {
      ADD_FAILURE() << "p1=" << p1 << " p2=" << p2 << " c1=" << c1 << " c2=" << c2
                    << " notifies=" << fake.notifies
                    << " offered=" << fake.offered.size();
    }
    if (!done) {
      return false;
    }
    return d.peripheral.messages.back() == up && d.central.messages.back() == down &&
           r1 == back1 && r2 == back2;
  }
};

TEST_F(EndToEnd, ThePeripheralAndTheCentralOpenAndTalkWithTheReportAtOnce) {
  for (const bool use : {false, true}) {
    fake.Reset();
    Duo d(fake, {.use = use});
    ASSERT_EQ(d.Open(), TPP_LINK_OK);
    ASSERT_TRUE(d.Arrive());
    EXPECT_TRUE(Conversation(d, 1)) << (use ? "use" : "connect");
    EXPECT_EQ(fake.violations, 0);
  }
}

TEST_F(EndToEnd, TheyTalkWithTheReportDelayed) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  fake.Delay(4);
  ASSERT_TRUE(d.Arrive());
  EXPECT_TRUE(Conversation(d, 2));
  EXPECT_EQ(fake.violations, 0);
}

TEST_F(EndToEnd, TheyTalkWhenTheStackRefusesOnceAndWhenItRefusesOften) {
  for (const int every : {1000, 2}) {  // once at the start, then one in two
    fake.Reset();
    Duo d(fake);
    ASSERT_EQ(d.Open(), TPP_LINK_OK);
    std::vector<std::int32_t> plan;
    plan.reserve(4000);
    for (int i = 0; i < 4000; i++) {
      plan.push_back(i % every == 0 ? TPP_LINK_E_WOULD_BLOCK : 0);
    }
    fake.NotifyOutcomes(plan);
    ASSERT_TRUE(d.Arrive());
    EXPECT_TRUE(Conversation(d, 3)) << every;
    EXPECT_EQ(fake.violations, 0);
    EXPECT_GT(static_cast<std::size_t>(fake.notifies.load()), d.central.messages.size());
  }
}

TEST_F(EndToEnd, AFailingReportEndsTheSessionAndAReconnectOpensAnotherOne) {
  for (const bool use : {false, true}) {
    fake.Reset();
    Duo d(fake, {.use = use});
    ASSERT_EQ(d.Open(), TPP_LINK_OK);
    ASSERT_TRUE(d.Arrive());
    ASSERT_TRUE(Conversation(d, 4));
    const int nonces = d.peripheral.nonces;
    int status = -1;
    bool accepted = false;
    ASSERT_TRUE(d.Run([&] {
      return accepted = accepted || d.peripheral.Publish(1, 32, bttest::Unit(40), true,
                                                         &status) == TPP_LINK_OK;
    }));
    fake.NotifyOutcomes({TPP_LINK_E_IO});  // the next report fails
    ASSERT_TRUE(d.Run([&] { return !d.peripheral.lost.empty(); }))
        << (use ? "use" : "connect") << " notifies=" << fake.notifies
        << " status=" << status;
    EXPECT_EQ(d.peripheral.lost.back(), TPP_LINK_LOST_TRANSPORT_DOWN);
    EXPECT_EQ(fake.disconnects,
              use ? 0 : 1);  // connect ends the connection, use leaves it to the central
    if (use) {
      fake.Subscribe(false);  // the central follows by subscribing again
    }
    ASSERT_TRUE(d.Run([&] { return !fake.subscribed; }));
    ASSERT_TRUE(d.Arrive());
    EXPECT_GT(d.peripheral.nonces, nonces);
    EXPECT_TRUE(Conversation(d, 5));
  }
}

TEST_F(EndToEnd, TheUnitSizeGrowsDuringAMessageAndLaterMessagesUseIt) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  ASSERT_TRUE(d.Arrive(23));
  fake.Delay(3);
  int p1 = -1, p2 = -1;
  d.peripheral.Publish(1, 32, bttest::Unit(400, 1), true, &p1);
  ASSERT_TRUE(d.Run([&] {  // three full units of the message are out
    std::size_t full = 0;
    for (const Bytes& u : fake.offered) {
      full += u.size() == 20 ? 1 : 0;
    }
    return full >= 3;
  }));
  fake.Mtu(247);  // in the middle of the message
  ASSERT_TRUE(d.Run([&] { return p1 == 0; }, 15000));
  const std::size_t before = fake.offered.size();
  d.peripheral.Publish(1, 32, bttest::Unit(400, 2), true, &p2);
  ASSERT_TRUE(d.Run([&] { return p2 == 0; }, 15000));
  std::size_t largest = 0;
  for (std::size_t i = 0; i < before; i++) {
    largest = std::max(largest, fake.offered[i].size());
  }
  EXPECT_LE(largest, 20U);  // the message under way kept its size
  largest = 0;
  for (std::size_t i = before; i < fake.offered.size(); i++) {
    largest = std::max(largest, fake.offered[i].size());
  }
  EXPECT_GT(largest, 100U);  // the next one used the new one
  EXPECT_LE(largest, 244U);
  EXPECT_EQ(d.central.messages.size(), 2U);
  EXPECT_EQ(fake.violations, 0);
  EXPECT_TRUE(d.peripheral.lost.empty());
}

TEST_F(EndToEnd, TheUnitSizeShrinksBelowAMessageAndTheSessionIsLostWithTheCauseMtu) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  ASSERT_TRUE(d.Arrive(247));
  fake.Hold(true);  // no report: the message cannot be finished before the size falls
  const int before = fake.notifies;
  int status = -1;
  d.peripheral.Publish(1, 32, bttest::Unit(600, 1), true, &status);
  ASSERT_TRUE(d.Run([&] { return fake.notifies > before; }));
  fake.Mtu(103);  // a unit of 100, below the packet size kept for the message
  ASSERT_TRUE(d.Run([&] { return !d.peripheral.lost.empty(); }));
  EXPECT_EQ(d.peripheral.lost.front(), TPP_LINK_LOST_MTU);
  EXPECT_EQ(status, TPP_LINK_STATUS_UNAVAILABLE);
  fake.Complete(0);  // the unit that the pump kept is reported, and dropped: not a fault
                     // of the link
  fake.Hold(false);
  d.mirror.Restart();  // the central is not told of a lost session: its own timers or its
                       // application start the next one
  ASSERT_TRUE(d.Run([&] { return d.peripheral.Open() && d.central.Open(); }))
      << d.Report();  // the next session uses the new size
  const std::size_t from = fake.offered.size();
  int again = -1;
  d.peripheral.Publish(1, 32, bttest::Unit(300, 3), true, &again);
  ASSERT_TRUE(d.Run([&] { return again == 0; }, 15000));
  for (std::size_t i = from; i < fake.offered.size(); i++) {
    EXPECT_LE(fake.offered[i].size(), 100U);
  }
  EXPECT_EQ(fake.violations, 0);
  EXPECT_EQ(fake.disconnects, 0);
  EXPECT_TRUE(fake.connected);  // a lost session is not a lost connection
}

}  // namespace
