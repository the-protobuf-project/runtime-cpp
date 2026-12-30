// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/report_test.cc The reports of the stack that do not
 * fit: one without an open notification, one of an old connection, and a unit that the
 * size left behind. @ingroup link_bluetooth */
#include <chrono>
#include <thread>

#include "link/drivers/bluetooth/test/rig.h"

namespace {

using bttest::Rig;
using bttest::Unit;

/// The tests of the reports of notifications, with a helper that brings a rig up.
class Report : public bttest::BtTest {
 protected:
  // A rig that is up with a unit of 244.
  void Up(Rig& r) {
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive();
    ASSERT_EQ(r.Events(), "UP:244");
  }
};

TEST_F(Report, AReportWithoutAnOpenNotificationIsIgnored) {
  Rig r;
  Up(r);
  fake.Raw(TPP_BT_NOTIFIED, 1, TPP_LINK_E_IO);
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  EXPECT_TRUE(r.Units().empty());
}

TEST_F(Report, ALateReportOfAnOldConnectionNeitherEndsNorAnswersTheNewOne) {
  Rig r;
  Up(r);
  fake.Hold(true);
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_E_WOULD_BLOCK);  // open on connection 1
  fake.Drop();
  fake.Flush();
  Arrive();
  EXPECT_EQ(r.Events(), "DOWN UP:244");
  fake.Raw(TPP_BT_NOTIFIED, 1, TPP_LINK_E_IO);  // connection 1 reports, late
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  EXPECT_EQ(
      r.Send(Unit(20)),
      TPP_LINK_E_WOULD_BLOCK);  // a new notification: the old one is not open any more
  EXPECT_EQ(fake.notifies, 2);
  fake.Complete(0);
  r.Units();
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);
}

TEST_F(Report,
       UnitsMadeForTheOldSizeAreDroppedUntilLinkIsToldTheNewOneAndAreAFaultAfter) {
  Rig r;
  Up(r);
  fake.Mtu(103);
  fake.Flush();
  EXPECT_TRUE(r.Units().empty());  // the pump's receive reads the record: the size is 100
                                   // here, and Link is told only at the next events
  EXPECT_EQ(r.Send(Unit(244)), TPP_LINK_OK);
  EXPECT_EQ(r.Send(Unit(244, 2)), TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 0);
  EXPECT_EQ(r.One(), "UNIT:100");  // now it is told
  EXPECT_EQ(r.Send(Unit(244)), TPP_LINK_OK);
  EXPECT_EQ(r.Events(), "DOWN");  // a unit made for a size that it was given is a fault
}

TEST_F(Report, TheUnitThatThePumpKeptAcrossTheFallOfTheSizeIsDroppedOnceAndNotAFault) {
  Rig r;
  Up(r);
  fake.Hold(true);
  EXPECT_EQ(r.Send(Unit(244)), TPP_LINK_E_WOULD_BLOCK);  // open, and kept by the pump
  fake.Mtu(103);
  fake.Flush();
  EXPECT_EQ(r.One(), "UNIT:100");
  EXPECT_EQ(r.Send(Unit(244)),
            TPP_LINK_E_WOULD_BLOCK);  // still waiting for the report of that notification
  fake.Complete(0);
  EXPECT_TRUE(r.Units().empty());
  EXPECT_EQ(r.Send(Unit(244)), TPP_LINK_OK);  // reported: the pump's unit is gone, and so
                                              // is the fault that it could look like
  EXPECT_EQ(fake.disconnects, 0);
  EXPECT_EQ(r.Events(), "");
  EXPECT_EQ(r.Send(Unit(244, 2)), TPP_LINK_OK);  // a new one of that size is a fault
  EXPECT_EQ(r.Events(), "DOWN");
}

TEST_F(Report, AUnitTheStackRefusedAndTheSizeThenFellIsDroppedWhenOfferedAgain) {
  Rig r;
  Up(r);
  fake.NotifyOutcomes({TPP_LINK_E_WOULD_BLOCK});
  EXPECT_EQ(r.Send(Unit(244)), TPP_LINK_E_WOULD_BLOCK);
  fake.Flush();
  r.Units();  // the report: not now
  fake.Mtu(103);
  fake.Flush();
  EXPECT_EQ(r.One(), "UNIT:100");
  std::this_thread::sleep_for(std::chrono::milliseconds(3));
  EXPECT_EQ(r.Send(Unit(244)),
            TPP_LINK_OK);  // offered again after the fall: dropped, the report of the new
                           // size ends its message
  EXPECT_EQ(fake.disconnects, 0);
  EXPECT_EQ(fake.notifies, 1);
}

}  // namespace
