// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/driver_codes_test.cc The reason codes of spec.md 4.7
 * that the application is told, and the reason code of the DISCONNECT on the wire, over a
 * scripted port: a wildcard that the CONNACK does not allow (no SUBSCRIBE, DISCONNECT
 * 0x00, told 0xA2), a SUBACK that refuses (DISCONNECT 0x00, told its own code), a unit
 * size below 20 (DISCONNECT 0x00, told 0x95). @ingroup link_mqtt */
#include <gtest/gtest.h>

#include "link/drivers/mqtt/tests/driver_rig.hpp"

namespace {

using namespace mqtt_test;

/// A host with no list whose broker says Wildcard Subscription Available 0 (wildcard 0)
/// or accepts it, then the SUBACK code when it is not 1 (subs is the number of SUBACKs
/// sent).
void Start(Hst& h, bool wildcard, std::uint32_t suback) {
  tpp_link_conn_event e;
  ASSERT_EQ(h.rc, 0);
  Wire* a = h.Link("dev-a");
  ASSERT_NE(a, nullptr);
  a->Event(&e);
  tpp_mqtt_connack c = {};
  c.present = TPP_MQTT_HAS_WILDCARD;
  c.wildcard = wildcard ? 1u : 0u;
  h.port.ConnackRaw(c);
  a->Event(&e);
  if (wildcard) {
    h.port.Event(TPP_MQTT_EV_SUBACK, suback);
  }
  a->Event(&e);
}

TEST(MqttCodes, AWildcardTheConnackDoesNotAllowSendsNoSubscribeAndIsTold0xA2) {
  Hst h;
  Start(h, false, 0);
  EXPECT_TRUE(
      h.port.filters
          .empty());  // no SUBSCRIBE, not for the wildcard and not for anything else
  EXPECT_EQ(h.port.disconnects,
            (std::vector<std::uint32_t>{0}));  // the DISCONNECT is 0x00
  EXPECT_EQ(h.net.stats.stopped, 0xA2u);       // the application is told 0xA2
  EXPECT_FALSE(h.port.open);
  h.port.now += 100000;
  tpp_link_conn_event e;
  h.wires[0]->Event(&e);
  EXPECT_EQ(h.port.connects, 1u);  // for good: no new attempt
}

TEST(MqttCodes, ARefusalOfTheWildcardIsTheCodeOfTheSuback) {
  for (std::uint32_t code : {0xA2u, 0x8Fu, 0x87u, 0x80u}) {
    Hst h;
    Start(h, true, code);
    ASSERT_EQ(h.port.filters.size(), 1u) << code;
    EXPECT_EQ(h.port.disconnects, (std::vector<std::uint32_t>{0}))
        << code;                                   // DISCONNECT 0x00 whatever the code
    EXPECT_EQ(h.net.stats.stopped, code) << code;  // told the SUBACK's own code
    EXPECT_EQ(h.net.stats.last_suback, code) << code;
  }
}

TEST(MqttCodes, AGrantOfQosZeroIsNoRefusalAndTheHostTriesAgain) {
  Hst h;
  Start(h, true, 0);  // reason code 0x00: a grant of QoS 0, which is no transport up
  EXPECT_EQ(h.port.disconnects, (std::vector<std::uint32_t>{0}));
  EXPECT_EQ(h.net.stats.stopped, 0u);
  EXPECT_EQ(h.net.stats.connects, 0u);
}

TEST(MqttCodes, ASubackThatRefusesAListedDeviceIsToldAndTriedAgain) {
  Hst h({"dev-a"});
  tpp_link_conn_event e;
  Wire* a = h.Link("dev-a");
  ASSERT_NE(a, nullptr);
  a->Event(&e);
  h.port.Connack();
  a->Event(&e);
  h.port.Event(TPP_MQTT_EV_SUBACK, 0x87);
  a->Event(&e);
  EXPECT_EQ(h.port.disconnects, (std::vector<std::uint32_t>{0}));
  EXPECT_EQ(h.net.stats.last_lost, 0x87u);  // told the SUBACK's own code
  EXPECT_EQ(h.net.stats.stopped, 0u);
  h.port.now += 1500;  // the wait of a host is 1 s at first
  a->Event(&e);
  EXPECT_EQ(h.port.connects, 2u);
}

TEST(MqttCodes, AUnitBelow20IsADisconnect0x00AndTheApplicationIsTold0x95) {
  Dev d;
  tpp_link_conn_event e;
  d.Event(&e);
  d.port.Connack(10,
                 30);  // a Maximum Packet Size that leaves no room for 20 bytes of unit
  d.Event(&e);
  d.port.Event(TPP_MQTT_EV_SUBACK, 1);
  EXPECT_EQ(d.Event(&e), 0);
  EXPECT_EQ(d.port.disconnects, (std::vector<std::uint32_t>{0}));
  EXPECT_EQ(d.net.stats.last_lost, 0x95u);
  EXPECT_EQ(d.net.stats.unit_down, 1u);
  d.port.now += 150;
  d.Event(&e);
  EXPECT_EQ(d.port.connects, 2u);  // and it tries again
}

}  // namespace
