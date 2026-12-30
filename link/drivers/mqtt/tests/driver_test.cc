// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/driver_test.cc The MQTT driver over a scripted client
 * port, with no broker: the conditions of 4.7 "Transport up and down", the unit size, the
 * in-flight limit, the order of the PUBACKs. @ingroup link_mqtt */
#include <gtest/gtest.h>

#include "link/drivers/mqtt/tests/driver_rig.hpp"

namespace {

using namespace mqtt_test;

TEST(MqttDriver, ConnectsSubscribesAndComesUpWithTheUnitOfTheRules) {
  Dev d;
  ASSERT_EQ(d.rc, 0);
  tpp_link_conn_event e;
  EXPECT_EQ(d.Event(&e), 0);
  EXPECT_EQ(d.port.connects, 1u);
  EXPECT_EQ(d.port.client_id, "dev-1");
  EXPECT_EQ(d.port.receive_max, 4u);
  d.port.Connack();
  EXPECT_EQ(d.Event(&e), 0);
  ASSERT_EQ(d.port.filters.size(), 1u);
  EXPECT_EQ(d.port.filters[0], "tpp/link/dev-1/to-device");
  EXPECT_EQ(d.Event(&e), 0);  // not up before the SUBACK
  d.port.Event(TPP_MQTT_EV_SUBACK, 1);
  ASSERT_EQ(d.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_UP));
  std::uint32_t u = 0;
  ASSERT_EQ(tpp_link_mqtt_unit_size(1000, false, 0, 26, 1, &u),
            0);  // "tpp/link/dev-1/from-device" is 26 bytes
  EXPECT_EQ(e.unit, u);
  EXPECT_EQ(e.unit, 1000u);  // no Maximum Packet Size from the broker: the unit is C
}

TEST(MqttDriver, ASmallMaximumPacketSizeShrinksTheUnit) {
  Dev d;
  tpp_link_conn_event e;
  d.Event(&e);
  d.port.Connack(10, 100);
  d.Event(&e);
  d.port.Event(TPP_MQTT_EV_SUBACK, 1);
  ASSERT_EQ(d.Event(&e), 1);
  std::uint32_t u = 0;
  ASSERT_EQ(tpp_link_mqtt_unit_size(1000, true, 100, 26, 1, &u), 0);
  EXPECT_EQ(e.unit, u);
  EXPECT_LT(e.unit, 100u);
  EXPECT_EQ(d.Send(e.unit), 0);
  EXPECT_EQ(d.Send(e.unit + 1), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(MqttDriver, WhatKeepsTheTransportDown) {
  struct Case {
    std::int32_t rm;
    std::uint32_t max_packet, suback, reason, said;
  };  // said: the reason code of the DISCONNECT on the wire when not 0 (0x00 for a unit
      // below 20: driver_codes_test)
  const Case cases[] = {
      {0, 0, 1, 0, 0x82},   // Receive Maximum 0
      {10, 0, 0x80, 0, 0},  // a SUBACK that refuses
      {10, 0, 1, 0x87, 0},  // a CONNACK that refuses
      {10, 30, 1, 0, 0},    // a Maximum Packet Size that leaves a unit below 20 bytes:
                            // DISCONNECT 0x00, the application is told 0x95
  };
  for (const Case& c : cases) {
    Dev d;
    tpp_link_conn_event e;
    d.Event(&e);
    d.port.Connack(c.rm, c.max_packet, c.reason);
    d.Event(&e);
    d.port.Event(TPP_MQTT_EV_SUBACK, c.suback);
    EXPECT_EQ(d.Event(&e), 0) << c.rm << " " << c.max_packet << " " << c.suback << " "
                              << c.reason;
    EXPECT_FALSE(d.link.up);
    if (c.said != 0) {
      ASSERT_FALSE(d.port.disconnects.empty());
      EXPECT_EQ(d.port.disconnects.back(), c.said);
    }
    d.port.now += 150;  // the next attempt comes after the wait
    d.Event(&e);
    EXPECT_EQ(d.port.connects, 2u);
  }
}

TEST(MqttDriver, MaximumQosZeroEndsTheConnection) {
  Dev d;
  tpp_link_conn_event e;
  d.Event(&e);
  tpp_mqtt_connack c = {};
  c.present = TPP_MQTT_HAS_MAX_QOS;
  c.max_qos = 0;
  d.port.ConnackRaw(c);
  d.Event(&e);
  ASSERT_FALSE(d.port.disconnects.empty());
  EXPECT_EQ(d.port.disconnects.back(), 0x9Bu);
}

TEST(MqttDriver, TheInFlightLimitIsTheReceiveMaximumAndASendWaitsForAFreePlace) {
  Dev d;
  ASSERT_TRUE(d.BringUp(2));
  EXPECT_EQ(d.Send(20), 0);
  EXPECT_EQ(d.Send(21), 0);
  EXPECT_EQ(d.Send(22), TPP_LINK_E_WOULD_BLOCK);  // the third is not skipped and not sent
  EXPECT_EQ(d.port.topics.size(), 2u);
  d.port.Event(TPP_MQTT_EV_PUBACK, 0, 1);
  EXPECT_EQ(d.Send(22), 0);
  EXPECT_EQ(d.port.sizes, (std::vector<std::uint32_t>{20, 21, 22}));
  EXPECT_EQ(d.port.topics[0], "tpp/link/dev-1/from-device");
  EXPECT_EQ(d.Send(d.link.unit + 1), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(MqttDriver, UnitsGoToTheLinkAndTheAcknowledgementFollowsTheHandOver) {
  Dev d;
  ASSERT_TRUE(d.BringUp());
  d.port.Message("tpp/link/dev-1/to-device", Bytes(30, 1), 5);
  d.port.Message("tpp/link/dev-1/to-device", Bytes(40, 2), 6);
  d.port.Message("tpp/link/dev-9/to-device", Bytes(40, 3),
                 7);  // not this device: ignored, acknowledged in its turn
  Bytes b;
  tpp_link_conn_event e;
  d.Event(&e);
  EXPECT_TRUE(d.port.acked.empty());  // nothing was handed over
  ASSERT_EQ(d.Receive(&b), 0);
  EXPECT_EQ(b, Bytes(30, 1));
  EXPECT_EQ(d.port.acked, (std::vector<std::uint32_t>{5}));
  ASSERT_EQ(d.Receive(&b), 0);
  EXPECT_EQ(b, Bytes(40, 2));
  EXPECT_EQ(d.port.acked, (std::vector<std::uint32_t>{5, 6, 7}));
  ASSERT_EQ(d.Receive(&b), 0);
  EXPECT_TRUE(b.empty());
  EXPECT_EQ(d.net.stats.ignored, 1u);
}

}  // namespace
