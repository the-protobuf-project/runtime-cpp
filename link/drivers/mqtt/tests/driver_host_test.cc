// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/driver_host_test.cc The MQTT driver as a host over a
 * scripted client port: the subscriptions, the links of several devices, the order of the
 * PUBACKs across them. @ingroup link_mqtt */
#include <gtest/gtest.h>

#include "link/drivers/mqtt/tests/driver_rig.hpp"

namespace {

using namespace mqtt_test;

/// Brings the host's connection up with the SUBACKs for n subscriptions.
void Up(Hst& h, std::uint32_t n) {
  tpp_link_conn_event e;
  h.wires[0]->Event(&e);
  h.port.Connack();
  h.wires[0]->Event(&e);
  for (std::uint32_t i = 0; i < n; i++) {
    h.port.Event(TPP_MQTT_EV_SUBACK, 1);
  }
  h.wires[0]->Event(&e);
}

TEST(MqttHost, ASubscriptionForEachDeviceOfTheList) {
  Hst h({"dev-a", "dev-b", "dev-c"});
  ASSERT_EQ(h.rc, 0);
  Wire* a = h.Link("dev-a");
  Wire* b = h.Link("dev-b");
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  EXPECT_EQ(h.Link("dev-z"), nullptr);  // not in the list
  EXPECT_EQ(h.Link("dev-a"), nullptr);  // the device has a link
  Up(h, 3);
  EXPECT_EQ(h.port.filters, (std::vector<std::string>{"tpp/link/dev-a/from-device",
                                                      "tpp/link/dev-b/from-device",
                                                      "tpp/link/dev-c/from-device"}));
  EXPECT_EQ(h.port.client_id, "host-1");
  EXPECT_TRUE(a->link.up);
  EXPECT_TRUE(b->link.up);
  EXPECT_EQ(a->link.topic_len, 24u);
  EXPECT_EQ(a->Send(25), 0);
  EXPECT_EQ(b->Send(26), 0);
  EXPECT_EQ(h.port.topics, (std::vector<std::string>{"tpp/link/dev-a/to-device",
                                                     "tpp/link/dev-b/to-device"}));
}

TEST(MqttHost, TheAcknowledgementsKeepTheOrderOfArrivalAcrossLinks) {
  Hst h({"dev-a", "dev-b"});
  Wire* a = h.Link("dev-a");
  Wire* b = h.Link("dev-b");
  Up(h, 2);
  h.port.Message("tpp/link/dev-a/from-device", Bytes(30, 1), 1);
  h.port.Message("tpp/link/dev-b/from-device", Bytes(31, 2), 2);
  h.port.Message("tpp/link/dev-b/from-device", Bytes(32, 3), 3);
  Bytes x;
  ASSERT_EQ(b->Receive(&x),
            0);  // b is first to take, a has not: nothing may be acknowledged yet
  EXPECT_EQ(x, Bytes(31, 2));
  EXPECT_TRUE(h.port.acked.empty());
  ASSERT_EQ(a->Receive(&x), 0);
  EXPECT_EQ(x, Bytes(30, 1));
  EXPECT_EQ(h.port.acked, (std::vector<std::uint32_t>{1, 2}));
  ASSERT_EQ(b->Receive(&x), 0);
  EXPECT_EQ(x, Bytes(32, 3));
  EXPECT_EQ(h.port.acked, (std::vector<std::uint32_t>{1, 2, 3}));
}

TEST(MqttHost, WithoutAListItSubscribesToTheWildcardAndAsksAboutUnknownDevices) {
  Hst h;
  ASSERT_EQ(h.rc, 0);
  std::vector<std::string> heard;
  h.opt.on_unknown_user = &heard;
  h.net.on_unknown_user = &heard;
  h.net.on_unknown = [](void* u, const std::uint8_t* id, std::uint32_t n) {
    static_cast<std::vector<std::string>*>(u)->emplace_back(
        reinterpret_cast<const char*>(id), n);
    return 0;
  };
  Wire* a = h.Link("dev-a");
  Up(h, 1);
  EXPECT_EQ(h.port.filters, (std::vector<std::string>{"tpp/link/+/from-device"}));
  h.port.Message("tpp/link/dev-q/from-device", Bytes(30, 1), 1);
  h.port.Message("tpp/link/dev-a/from-device", Bytes(30, 2), 2);
  Bytes x;
  ASSERT_EQ(a->Receive(&x), 0);
  EXPECT_EQ(x, Bytes(30, 2));
  EXPECT_EQ(heard, (std::vector<std::string>{"dev-q"}));
  EXPECT_EQ(h.port.acked, (std::vector<std::uint32_t>{1, 2}));
}

TEST(MqttHost, ABrokerWithoutWildcardsStopsAHostThatNeedsThem) {
  Hst h;
  Wire* a = h.Link("dev-a");
  tpp_link_conn_event e;
  a->Event(&e);
  tpp_mqtt_connack c = {};
  c.present = TPP_MQTT_HAS_WILDCARD;
  c.wildcard = 0;
  h.port.ConnackRaw(c);
  a->Event(&e);
  EXPECT_EQ(h.net.stats.stopped, 0xA2u);
  h.port.now += 100000;
  a->Event(&e);
  EXPECT_EQ(h.port.connects, 1u);
}

}  // namespace
