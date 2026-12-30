// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/machine_test.cc The records of a stack turned into
 * events and units: the rules of api.md section 7.1, one test each, for connect and for
 * use where it matters. @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/rig.h"

namespace {

using bttest::Rig;
using bttest::Unit;

/// The tests of the state machine of the binding.
class Machine : public bttest::BtTest {};

TEST_F(Machine, UpComesOnlyAfterTheStackReportedTheSubscription) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Mtu(247);
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UP:244");
  EXPECT_EQ(r.Events(), "");
}

TEST_F(Machine, UpCarriesTheUnitSizeOfThatMoment) {
  for (const auto& [att, unit] :
       {std::pair{23, 20}, {185, 182}, {247, 244}, {517, 244}}) {
    Rig r;
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive(att);
    EXPECT_EQ(r.Events(), "UP:" + std::to_string(unit)) << "ATT_MTU " << att;
    fake.Drop();
    fake.Flush();
    EXPECT_EQ(r.Events(), "DOWN");
  }
}

TEST_F(Machine, TheUnitSizeIsAtMostMaxUnitAndAtLeast20) {
  Rig r({.max_unit = 100});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(517);
  EXPECT_EQ(r.Events(), "UP:100");
  fake.Mtu(24);  // an ATT MTU below 23 + the header is still a unit of 20
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:21");
  fake.Mtu(23);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:20");
}

TEST_F(Machine, EveryConnectionStartsAt20) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(247);
  EXPECT_EQ(r.Events(), "UP:244");
  fake.Drop();
  fake.Flush();
  EXPECT_EQ(r.Events(), "DOWN");
  Arrive(0);  // the central never asks for an MTU
  EXPECT_EQ(r.Events(), "UP:20");
}

TEST_F(Machine, AChangeOfTheMtuIsReportedAtOnceWhenUpGrowthAndShrinkAlike) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(23);
  EXPECT_EQ(r.Events(), "UP:20");
  fake.Mtu(185);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:182");
  fake.Mtu(100);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:97");
  fake.Mtu(100);  // the same again: nothing changed
  fake.Mtu(517);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:244");
}

TEST_F(Machine, AnMtuBeforeTheSubscriptionIsHeldForTheUp) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Mtu(100);
  fake.Mtu(185);
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UP:182");
}

TEST_F(Machine, DownAtADisconnectAndNothingForAConnectionThatWasNeverUp) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Drop();
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  Arrive();
  EXPECT_EQ(r.Events(), "UP:244");
  fake.Drop();
  fake.Flush();
  EXPECT_EQ(r.Events(), "DOWN");
}

TEST_F(Machine, DownAtDisabledNotificationsAndUpAgainWhenTheyAreEnabled) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(185);
  EXPECT_EQ(r.Events(), "UP:182");
  fake.Subscribe(false);
  fake.Flush();
  EXPECT_EQ(r.Events(), "DOWN");
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UP:182");
}

TEST_F(Machine, ANewConnectionWithoutADisconnectRecordIsADownAndAFreshStart) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  EXPECT_EQ(r.Events(), "UP:244");
  fake.Connect();  // the DISCONNECTED of the old one never came
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(),
            "DOWN UP:20");  // the old connection is over, the new one starts at 20
}

TEST_F(Machine, RecordsOfAnOldGenerationAreDropped) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  EXPECT_EQ(r.Events(), "UP:244");
  fake.Raw(TPP_BT_NOTIFIED, 0,
           TPP_LINK_E_IO);  // a late report of a connection that is over
  fake.Raw(TPP_BT_WRITE, 0, 0, Unit(10));
  fake.Raw(TPP_BT_SUBSCRIBED, 99, 0);
  fake.Raw(TPP_BT_MTU, 5, 23);
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  EXPECT_TRUE(r.Units().empty());
  EXPECT_EQ(fake.post_rc, TPP_LINK_OK);  // dropped, not refused
}

}  // namespace
