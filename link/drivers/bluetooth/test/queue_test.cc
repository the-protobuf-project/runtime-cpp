// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/test/queue_test.cc A full hand-over queue never drops a record silently (spec.md section 4.1): what was queued before is delivered, then the binding reports DOWN;
 * connect asks for the disconnect, use never ends the connection and comes up again. The producer is the fake stack's task. @ingroup link_bluetooth */
#include <atomic>
#include <chrono>
#include <thread>

#include "link/drivers/bluetooth/test/rig.h"

namespace {

using btfake::Bytes;
using bttest::Rig;
using bttest::Unit;

/// The tests of the receive queue of the binding, with a helper that sends a burst of units.
class Queue : public bttest::BtTest {
 protected:
  // The numbered units 0..n-1 from the stack's task, as one burst.
  void Burst(int n) {
    for (int i = 0; i < n; i++) {
      fake.Write(Bytes{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i >> 8), 7});
    }
    fake.Flush();
  }
};

/// The number a unit carries in its first two bytes, little-endian.
int Number(const Bytes& u) {
  return u[0] | u[1] << 8;
}

TEST_F(Queue, AFullQueueDeliversWhatWasQueuedBeforeItAndThenReportsDown) {
  Rig r({.slots = 4});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  Burst(10);
  EXPECT_EQ(fake.refused_posts, 6);
  EXPECT_EQ(fake.post_rc, TPP_LINK_E_WOULD_BLOCK);
  const auto units = r.Units();
  ASSERT_EQ(units.size(), 4U);  // exactly the four that fitted, in order: no gap before the DOWN
  for (std::size_t i = 0; i < units.size(); i++) {
    EXPECT_EQ(Number(units[i]), static_cast<int>(i));
  }
  EXPECT_EQ(r.Events(), "DOWN");
}

TEST_F(Queue, WithConnectTheLossAsksThePortToDisconnectAndTheCentralStartsAgain) {
  Rig r({.slots = 4});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  Burst(10);
  r.Units();
  EXPECT_EQ(r.Events(), "DOWN");
  EXPECT_EQ(fake.disconnects, 1);
  EXPECT_TRUE(fake.WaitFor([&] { return !fake.connected; }));
  Arrive();
  EXPECT_EQ(r.Events(), "UP:244");  // the central came back: a new session
  EXPECT_EQ(fake.stops, 0);
}

TEST_F(Queue, WithUseTheLossNeverEndsTheConnectionAndComesUpAgain) {
  Rig r({.use = true, .slots = 4});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  Burst(10);
  EXPECT_EQ(r.Units().size(), 4U);
  EXPECT_EQ(r.Events(), "DOWN UP:244");  // when the queue is read and the subscription still stands
  EXPECT_EQ(fake.disconnects, 0);
  EXPECT_EQ(fake.stops, 0);
  EXPECT_TRUE(fake.connected);
  fake.Write(Unit(10));  // and units pass again
  fake.Flush();
  EXPECT_EQ(r.Units().size(), 1U);
}

TEST_F(Queue, WithUseALossAfterTheSubscriptionWasDisabledDoesNotComeUp) {
  Rig r({.use = true, .slots = 4});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  fake.Subscribe(false);  // the DOWN is queued; the burst after it overflows
  Burst(5);
  EXPECT_EQ(r.Events(), "DOWN");
  EXPECT_EQ(r.Events(), "");
}

TEST_F(Queue, AfterARefusalEveryRecordIsRefusedUntilTheBindingHasSeenIt) {
  Rig r({.slots = 2});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Mtu(247);
  fake.Subscribe(true);  // the third record does not fit
  fake.Write(Unit(20));
  fake.Flush();
  EXPECT_EQ(fake.refused_posts, 2);
  EXPECT_EQ(r.Events(), "");  // CONNECTED and MTU are read; the subscription was lost, so nothing is up
  EXPECT_EQ(fake.disconnects, 1);
  fake.Write(Unit(20));  // after the binding saw the loss, records are taken again (and ignored until the connection is over)
  fake.Flush();
  EXPECT_EQ(fake.refused_posts, 2);
}

TEST_F(Queue, AfterALossConnectIgnoresRecordsUntilTheNextConnection) {
  Rig r({.slots = 4});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.QuietDisconnect(true);  // the port is asked to disconnect and does not post anything
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  Burst(10);
  r.Units();
  EXPECT_EQ(r.Events(), "DOWN");
  fake.Write(Unit(20));
  fake.Subscribe(false);
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  EXPECT_TRUE(r.Units().empty());
  Arrive();  // a new connection ends the ignoring
  EXPECT_EQ(r.Events(), "UP:244");
}

TEST_F(Queue, ARecordLongerThanTheQueueKeepsIsPostedWithItsTrueLength) {
  Rig r({.max_unit = 100});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(517);
  ASSERT_EQ(r.Events(), "UP:100");
  fake.Write(Unit(300));
  fake.Flush();
  EXPECT_EQ(fake.post_rc, TPP_LINK_OK);
  EXPECT_TRUE(r.Units().empty());
  EXPECT_EQ(r.Events(), "DOWN");
}

TEST_F(Queue, BadArgumentsOfPostAreRefused) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(tpp_bt_post(nullptr, TPP_BT_MTU, 0, 0, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  Arrive();
  fake.Raw(0, 1, 0);
  fake.Flush();
  EXPECT_EQ(fake.post_rc, TPP_LINK_E_INVALID_ARGUMENT);
  fake.Raw(7, 1, 0);
  fake.Flush();
  EXPECT_EQ(fake.post_rc, TPP_LINK_E_INVALID_ARGUMENT);
}

// Whatever the speed of the consumer: units arrive in order, and a gap is always shown by a DOWN.
void NoGapWithoutADown(Rig& r, btfake::Stack& fake, int total) {
  std::atomic<bool> produced{false};
  std::thread producer([&] {
    for (int i = 0; i < total; i++) {
      fake.Write(Bytes{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i >> 8), 7});
    }
    fake.Flush();
    produced = true;
  });
  int last = -1, delivered = 0, downs = 0;
  bool down_since_last = false;
  for (int round = 0; !produced || round % 4 != 0; round++) {
    for (const Bytes& u : r.Units()) {
      EXPECT_TRUE(Number(u) == last + 1 || down_since_last) << "unit " << Number(u) << " after " << last;
      EXPECT_GT(Number(u), last);
      last = Number(u);
      down_since_last = false;
      delivered++;
    }
    const std::string e = r.Events();
    for (std::size_t at = e.find("DOWN"); at != std::string::npos; at = e.find("DOWN", at + 1)) {
      downs++;
    }
    down_since_last = down_since_last || e.find("DOWN") != std::string::npos;
    if (round % 8 == 0) {
      std::this_thread::sleep_for(std::chrono::microseconds(300));
    }
  }
  producer.join();
  EXPECT_TRUE(delivered == total || downs > 0) << delivered << " delivered, " << downs << " downs";
}

TEST_F(Queue, ConcurrentProducerNeverLeavesAGapBeforeADownWithConnect) {
  Rig r({.slots = 8});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  NoGapWithoutADown(r, fake, 20000);
}

TEST_F(Queue, ConcurrentProducerNeverLeavesAGapBeforeADownWithUse) {
  Rig r({.use = true, .slots = 8});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  NoGapWithoutADown(r, fake, 20000);
}

}  // namespace
