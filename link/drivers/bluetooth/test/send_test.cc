// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/send_test.cc send: one notification at a time,
 * WOULD_BLOCK until the stack's report was read, and what ends a connection.
 * @ingroup link_bluetooth */
#include <chrono>
#include <thread>

#include "link/drivers/bluetooth/test/rig.h"
#include "link/platforms/os/os.h"

namespace {

using btfake::Bytes;
using bttest::Rig;
using bttest::Unit;

/// The tests of sending, with a helper that brings a rig up.
class Send : public bttest::BtTest {
 protected:
  // A rig that is up with a unit of 244 (kind: connect, or use).
  void Up(Rig& r) {
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive();
    ASSERT_EQ(r.Events(), "UP:244");
  }
};

TEST_F(Send, OpensOneNotificationAndAnswersWouldBlockUntilItsReportWasRead) {
  Rig r;
  Up(r);
  fake.Hold(true);
  const Bytes u = Unit(30);
  EXPECT_EQ(r.Send(u), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(r.Send(u), TPP_LINK_E_WOULD_BLOCK);  // open: the port is not called again
  EXPECT_EQ(fake.notifies, 1);
  fake.Complete(0);
  EXPECT_EQ(r.Send(u), TPP_LINK_E_WOULD_BLOCK);  // the report is queued but not read
  EXPECT_TRUE(r.Units().empty());                // reading it
  EXPECT_EQ(r.Send(u), TPP_LINK_OK);             // the same unit is now taken
  EXPECT_EQ(fake.notifies, 1);
  Bytes heard;
  ASSERT_TRUE(fake.Heard(&heard));
  EXPECT_EQ(heard, u);
  EXPECT_EQ(r.Send(Unit(31, 2)),
            TPP_LINK_E_WOULD_BLOCK);  // the next unit opens the next notification
  EXPECT_EQ(fake.notifies, 2);
  EXPECT_EQ(fake.violations, 0);
}

TEST_F(Send, TheReportMayComeInsideTheCallOfNotify) {
  Rig r;
  Up(r);
  fake.Inline(true);
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_E_WOULD_BLOCK);
  r.Units();
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 1);
}

TEST_F(Send, TheReportMayComeFromTheStacksTaskAfterADelay) {
  Rig r;
  Up(r);
  fake.Delay(15);
  const Bytes u = Unit(100);
  std::int32_t rc = r.Send(u);
  for (int i = 0; i < 3000 && rc != TPP_LINK_OK; i++) {
    r.Units();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    rc = r.Send(u);
  }
  EXPECT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 1);
}

TEST_F(Send, AReportOfNotNowMeansOfferTheSameUnitAgain) {
  Rig r;
  Up(r);
  fake.NotifyOutcomes({TPP_LINK_E_WOULD_BLOCK, 0});
  const Bytes u = Unit(50, 9);
  EXPECT_EQ(r.Send(u), TPP_LINK_E_WOULD_BLOCK);
  fake.Flush();
  r.Units();
  std::this_thread::sleep_for(std::chrono::milliseconds(3));
  EXPECT_EQ(r.Send(u),
            TPP_LINK_E_WOULD_BLOCK);  // a second notification for the same unit
  EXPECT_EQ(fake.notifies, 2);
  ASSERT_EQ(fake.offered.size(), 2U);
  EXPECT_EQ(fake.offered[1], fake.offered[0]);
  fake.Flush();
  r.Units();
  EXPECT_EQ(r.Send(u), TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 2);
  EXPECT_EQ(fake.violations, 0);
}

TEST_F(Send, ANotificationThatTheStackRefusedIsNotOfferedAgainWithinTheMillisecond) {
  Rig r;
  Up(r);
  bool paced = false;
  for (int attempt = 0; attempt < 50 && !paced; attempt++) {
    fake.NotifyOutcomes({TPP_LINK_E_WOULD_BLOCK, 0, 0});
    const int before = fake.notifies;
    EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_E_WOULD_BLOCK);
    fake.Flush();
    const std::uint64_t t = tpp_os_now_ms();
    r.Units();
    if (tpp_os_now_ms() == t) {  // no millisecond passed since the report was read
      EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_E_WOULD_BLOCK);
      EXPECT_EQ(fake.notifies, before + 1);
      paced = true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    while (r.Send(Unit(20)) != TPP_LINK_OK) {
      fake.Flush();
      r.Units();
    }
  }
  EXPECT_TRUE(paced);
}

TEST_F(Send, AFailedReportEndsTheConnectionAndConnectAsksForTheDisconnect) {
  for (const bool use : {false, true}) {
    fake.Reset();
    Rig r({.use = use});
    Up(r);
    fake.NotifyOutcomes({TPP_LINK_E_IO});
    EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_E_WOULD_BLOCK);
    fake.Flush();
    EXPECT_TRUE(r.Units().empty());
    EXPECT_EQ(r.Events(), "DOWN");
    EXPECT_EQ(fake.disconnects, use ? 0 : 1);
    EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);  // down: taken, nothing sent
    EXPECT_EQ(fake.notifies, 1);
    fake.Subscribe(false);
    fake.Subscribe(true);  // use stays down until the central subscribes again
    fake.Flush();
    EXPECT_EQ(r.Events(), use ? "UP:244" : "");
  }
}

TEST_F(Send, AnErrorOfNotifyEndsTheConnectionToo) {
  Rig r;
  Up(r);
  fake.FailNotify(TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);
  EXPECT_EQ(r.Events(), "DOWN");
  EXPECT_EQ(fake.disconnects, 1);
}

TEST_F(Send, AUnitLongerThanTheUnitSizeIsNotHandedToTheStackAndEndsTheConnection) {
  for (const bool use : {false, true}) {
    fake.Reset();
    Rig r({.use = use});
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive(23);
    ASSERT_EQ(r.Events(), "UP:20");
    EXPECT_EQ(r.Send(Unit(21)), TPP_LINK_OK);
    EXPECT_EQ(fake.notifies, 0);
    EXPECT_EQ(r.Events(), "DOWN");
    EXPECT_EQ(fake.disconnects, use ? 0 : 1);
    fake.Drop();
    Arrive(0);  // the next connection starts at 20 again
    EXPECT_EQ(r.Events(), "UP:20");
  }
}

TEST_F(Send, ADownConnectionTakesUnitsAndSendsNone) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);  // no connection
  fake.Connect();
  fake.Flush();
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);  // connected, not subscribed
  fake.Subscribe(true);
  fake.Flush();
  r.Events();
  fake.Drop();
  fake.Flush();
  r.Events();
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);  // disconnected
  EXPECT_EQ(fake.notifies, 0);
  EXPECT_EQ(fake.violations, 0);
}

}  // namespace
