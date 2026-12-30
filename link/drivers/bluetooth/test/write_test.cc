// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/write_test.cc Received units: handed to Link only
 * while up, never past a DOWN, in order; a write that is too long ends the connection.
 * @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/rig.h"

namespace {

using btfake::Bytes;
using bttest::Rig;
using bttest::Unit;

/// The tests of the writes of the central.
class Write : public bttest::BtTest {};

TEST_F(Write, AReceivedUnitNeverPassesADown) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  fake.Write(Unit(30, 1));
  fake.Drop();
  fake.Connect();
  fake.Subscribe(true);
  fake.Write(Unit(20, 2));
  fake.Flush();
  const auto first = r.Units();  // the unit before the end of the connection, and no more
  ASSERT_EQ(first.size(), 1U);
  EXPECT_EQ(first[0], Unit(30, 1));
  EXPECT_TRUE(r.Units().empty());  // stops at the DOWN
  EXPECT_EQ(r.One(), "DOWN");
  EXPECT_TRUE(r.Units().empty());  // and at the UP of the new connection
  EXPECT_EQ(r.One(), "UP:20");
  const auto second = r.Units();
  ASSERT_EQ(second.size(), 1U);
  EXPECT_EQ(second[0], Unit(20, 2));
}

TEST_F(Write, AWriteWhileNotUpIsNotDelivered) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  fake.Connect();
  fake.Write(Unit(20, 1));
  fake.Flush();
  EXPECT_TRUE(r.Units().empty());
  fake.Subscribe(true);
  fake.Write(Unit(20, 2));
  fake.Flush();
  EXPECT_TRUE(r.Units().empty());  // the UP is an event first
  EXPECT_EQ(r.Events(), "UP:20");
  EXPECT_EQ(r.Units().size(), 1U);
}

TEST_F(Write, EventsStopAtAUnitAndReceiveStopsAtAnEvent) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(23);
  ASSERT_EQ(r.Events(), "UP:20");
  fake.Write(Unit(20, 1));
  fake.Mtu(185);
  fake.Write(Unit(100, 2));
  fake.Flush();
  tpp_link_conn_event e = {};
  EXPECT_EQ(tpp_bt_events(r.conn.slot.bytes, &e), 0);  // a unit comes first
  Bytes buf(300);
  std::uint32_t n = 0;
  ASSERT_EQ(r.conn.ops.receive(r.conn.ops.user, buf.data(), 300, &n), TPP_LINK_OK);
  EXPECT_EQ(n, 20U);
  ASSERT_EQ(r.conn.ops.receive(r.conn.ops.user, buf.data(), 300, &n), TPP_LINK_OK);
  EXPECT_EQ(n, 0U);  // the change of the unit size is an event
  ASSERT_EQ(tpp_bt_events(r.conn.slot.bytes, &e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_UNIT));
  EXPECT_EQ(e.unit, 182U);
  ASSERT_EQ(r.conn.ops.receive(r.conn.ops.user, buf.data(), 300, &n), TPP_LINK_OK);
  EXPECT_EQ(n, 100U);  // sent for the new size, and it is not too long for it
}

TEST_F(Write, ReceivedUnitsKeepTheirOrder) {
  Rig r({.slots = 64});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  for (int i = 0; i < 60; i++) {
    fake.Write(Unit(5 + static_cast<std::size_t>(i), static_cast<std::uint8_t>(i)));
  }
  fake.Flush();
  const auto units = r.Units();
  ASSERT_EQ(units.size(), 60U);
  for (std::size_t i = 0; i < units.size(); i++) {
    EXPECT_EQ(units[i], Unit(5 + i, static_cast<std::uint8_t>(i)));
  }
}

TEST_F(Write, AWriteLongerThanTheUnitSizeEndsTheConnection) {
  for (const bool use : {false, true}) {
    fake.Reset();
    Rig r({.use = use});
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    Arrive(23);
    ASSERT_EQ(r.Events(), "UP:20");
    fake.Write(Unit(20, 1));
    fake.Write(Unit(21, 2));  // one byte too many for the unit size
    fake.Write(Unit(20, 3));
    fake.Flush();
    const auto units = r.Units();
    ASSERT_EQ(units.size(), 1U);
    EXPECT_EQ(units[0], Unit(20, 1));
    EXPECT_EQ(r.Events(), "DOWN");
    EXPECT_EQ(fake.disconnects, use ? 0 : 1);  // use never ends the connection
    fake.Subscribe(false);
    fake.Subscribe(true);
    fake.Flush();
    EXPECT_EQ(r.Events(),
              use ? "UP:20" : "");  // use is up again when the central subscribes again
  }
}

TEST_F(Write, AWriteLongerThanTheBufferOfLinkEndsTheConnection) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  fake.Write(Unit(100));
  fake.Flush();
  EXPECT_TRUE(r.Units(50).empty());
  EXPECT_EQ(r.Events(), "DOWN");
  EXPECT_EQ(fake.disconnects, 1);
}

TEST_F(Write, AnEmptyWriteIsDroppedAndTheConnectionStays) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();
  ASSERT_EQ(r.Events(), "UP:244");
  fake.Write({});
  fake.Write(Unit(20));
  fake.Flush();
  EXPECT_EQ(r.Units().size(), 1U);
  EXPECT_EQ(r.Events(), "");
}

}  // namespace
