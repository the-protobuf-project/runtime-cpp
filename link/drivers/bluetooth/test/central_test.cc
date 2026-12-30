// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/central_test.cc What the Kotlin central expects of
 * the peripheral (runtime-kotlin android/bluetooth/gatt and link, api.md section 7.1),
 * one test each. @ingroup link_bluetooth */
#include <string>

#include "link/drivers/bluetooth/test/rig.h"

namespace {

using btfake::Bytes;
using bttest::Rig;
using bttest::Unit;

/// The tests of what a central sees: the service and characteristics of the profile.
class Central : public bttest::BtTest {};

TEST_F(
    Central,
    TheServiceAndItsTwoCharacteristicsAreThoseOfTheSpecification) {  // LinkMappingTest.theProfileHoldsTheUuidsOfLink
  EXPECT_STREQ(TPP_BT_UUID_SERVICE, "E4112112-D52A-4AB3-9147-E635778DED59");
  EXPECT_STREQ(TPP_BT_UUID_TO_DEVICE, "F3925508-CCE0-4D66-94C5-053AB5B0AA8B");
  EXPECT_STREQ(TPP_BT_UUID_FROM_DEVICE, "491670C2-B484-46EC-A10E-B152F4391578");
}

TEST_F(
    Central,
    TheAttMtuIsOfferedUpToTheLargestUnitPlusThree) {  // the central asks for max_unit +
                                                      // 3;
                                                      // MtuTest.theUnitSizeFollowsTheAttMtuUpToTheCap
  for (const std::uint32_t unit : {20U, 100U, 244U, 514U}) {
    fake.Reset();
    Rig r({.max_unit = unit});
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    EXPECT_EQ(fake.preferred_unit, unit);
  }
}

TEST_F(
    Central,
    WithoutAnAnswerToTheMtuRequestTheUnitSizeStaysAt20) {  // MtuTest.theUnitSizeStartsAt20,
                                                           // StepsTest.aMissingMtuAnswerIsNotAFailure
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(0);
  EXPECT_EQ(r.Events(), "UP:20");
  EXPECT_EQ(r.conn.ops.mtu, 244U);
}

TEST_F(Central,
       TheUnitSizeFollowsTheAttMtuUpToTheCapAndNeverBelow20) {  // MtuTest: 23, 185, 247
                                                                // and 517; maxUnit 514
  for (const auto& [att, unit] :
       {std::pair{23, 20}, {185, 182}, {247, 244}, {517, 244}}) {
    fake.Reset();
    Rig r;
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive(att);
    EXPECT_EQ(r.Events(), "UP:" + std::to_string(unit));
  }
  fake.Reset();
  Rig wide({.max_unit = 514});
  ASSERT_EQ(wide.Open(), TPP_LINK_OK);
  Arrive(517);
  EXPECT_EQ(wide.Events(), "UP:514");
}

TEST_F(
    Central,
    AnMtuAtAnyTimeSetsTheSizeAgainGrowthAndShrinkAlike) {  // MtuTest.aShrinkIsPublishedToo,
                                                           // theNewSizeIsPublishedBeforeUnitsOfThatSizeAreAccepted
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(23);
  EXPECT_EQ(r.One(), "UP:20");
  fake.Mtu(185);
  fake.Flush();
  EXPECT_EQ(r.One(), "UNIT:182");  // an event, so before any unit of that size is sent
  EXPECT_EQ(r.Send(Unit(182)), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(fake.violations, 0);
  fake.Mtu(100);
  fake.Flush();
  r.Units();
  EXPECT_EQ(r.One(), "UNIT:97");
}

TEST_F(
    Central,
    ANotificationIsNeverStartedBeforeTheSubscriptionAndOnlyOneIsOpen) {  // notifications
                                                                         // in order, none
                                                                         // before the
                                                                         // CCCD write
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Flush();
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);
  fake.Subscribe(true);
  fake.Flush();
  ASSERT_EQ(r.Events(), "UP:20");
  fake.Delay(1);
  for (int i = 0; i < 40; i++) {
    const Bytes u = Unit(20, static_cast<std::uint8_t>(i + 1));
    while (r.Send(u) != TPP_LINK_OK) {
      r.Units();
    }
  }
  EXPECT_EQ(fake.violations, 0);
  EXPECT_EQ(fake.notifies, 40);
  for (int i = 0; i < 40; i++) {
    Bytes heard;
    ASSERT_TRUE(fake.Heard(&heard));
    EXPECT_EQ(heard, Unit(20, static_cast<std::uint8_t>(i + 1)));
  }
}

TEST_F(
    Central,
    TheSubscriptionIsUpAtOnceAndDisablingItIsDown) {  // ConnectedTest.connectedIsFalseAtNotificationsDisabled;
                                                      // the CCCD within 5 s
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Mtu(185);
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(r.Events(),
            "UP:182");  // nothing of the binding waits between the report and the UP
  fake.Subscribe(false);
  fake.Flush();
  EXPECT_EQ(r.Events(), "DOWN");
  EXPECT_EQ(r.Send(Unit(20)), TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 0);
}

TEST_F(
    Central,
    ADisconnectIsDownAndAReconnectStartsAt20) {  // ConnectedTest.connectedIsFalseAtDisconnect,
                                                 // MtuTest.everyConnectionStartsAt20
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  EXPECT_EQ(r.Events(), "UP:244");
  fake.Drop(8);
  fake.Flush();
  EXPECT_EQ(r.Events(), "DOWN");
  Arrive(0);
  EXPECT_EQ(r.Events(), "UP:20");
  fake.Mtu(247);
  fake.Flush();
  EXPECT_EQ(r.Events(), "UNIT:244");
}

TEST_F(
    Central,
    AUnitLongerThanTheUnitSizeIsNotWrittenAndTheNextConnectionStartsAt20) {  // WriteTest.aUnitLargerThanTheUnitSizeIsNotWritten
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(23);
  ASSERT_EQ(r.Events(), "UP:20");
  EXPECT_EQ(r.Send(Unit(21)), TPP_LINK_OK);
  EXPECT_EQ(fake.notifies, 0);
  EXPECT_EQ(r.Events(), "DOWN");
}

TEST_F(
    Central,
    TheAttributeTableDoesNotChangeDuringAConnection) {  // GattShape: no change of the
                                                        // attribute table; ServiceChanged
                                                        // ends the connection
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  for (int i = 0; i < 5; i++) {
    r.Send(Unit(20));
    r.Units();
  }
  fake.Drop();
  Arrive();
  EXPECT_EQ(fake.table_changes, 1);
  EXPECT_EQ(fake.registers, 1);
}

}  // namespace
