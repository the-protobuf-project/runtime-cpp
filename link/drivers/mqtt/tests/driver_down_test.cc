// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/driver_down_test.cc The MQTT driver over a scripted
 * client port: a connection that ends, a takeover, the attempts, the options that are
 * refused. @ingroup link_mqtt */
#include <gtest/gtest.h>

#include "link/drivers/mqtt/tests/driver_rig.hpp"

namespace {

using namespace mqtt_test;

TEST(MqttDriverDown, ALostConnectionTellsTheLinkAndNothingOfItSurvives) {
  Dev d;
  ASSERT_TRUE(d.BringUp());
  d.port.Message("tpp/link/dev-1/to-device", Bytes(30, 1),
                 5);  // handed to the driver, not yet to the link
  d.port.busy = true;
  EXPECT_EQ(d.Send(20), TPP_LINK_E_WOULD_BLOCK);  // the pump holds this unit
  d.port.Event(TPP_MQTT_EV_LOST, 0);
  tpp_link_conn_event e;
  ASSERT_EQ(d.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_DOWN));
  EXPECT_EQ(
      d.Send(20),
      0);  // the held unit of the old connection is discarded, never sent on the next
  EXPECT_EQ(d.net.stats.discarded, 1u);
  Bytes b;
  ASSERT_EQ(d.Receive(&b), 0);
  EXPECT_TRUE(b.empty());
  d.port.busy = false;
  d.port.now += 99;
  d.Event(&e);
  EXPECT_EQ(d.port.connects, 1u);  // the wait of 100 ms is not over
  d.port.now += 2;
  d.Event(&e);
  EXPECT_EQ(d.port.connects, 2u);
  ASSERT_TRUE(d.port.topics.empty());
  d.port.Connack();
  d.Event(&e);
  d.port.Event(TPP_MQTT_EV_SUBACK, 1);
  ASSERT_EQ(d.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_UP));
  ASSERT_EQ(d.Receive(&b), 0);
  EXPECT_TRUE(b.empty());  // the message of the old connection was not kept
  EXPECT_EQ(d.net.stats.connects, 2u);
  EXPECT_EQ(d.net.stats.downs, 1u);
}

TEST(MqttDriverDown, TheWaitBetweenAttemptsDoublesToTheLongest) {
  Dev d;
  tpp_link_conn_event e;
  std::vector<std::uint64_t> at;
  for (int i = 0; i < 6; i++) {
    d.Event(&e);
    at.push_back(d.port.now);
    d.port.Connack(10, 0, 0x87);  // refused each time
    d.Event(&e);
    const std::uint32_t before = d.port.connects;
    while (d.port.connects == before) {
      d.port.now += 10;
      d.Event(&e);
    }
  }
  EXPECT_EQ(d.port.connects, 7u);
  EXPECT_EQ(at[1] - at[0], 100u);
  EXPECT_EQ(at[2] - at[1], 200u);
  EXPECT_EQ(at[3] - at[2], 400u);
  EXPECT_EQ(at[5] - at[4], 400u);
}

TEST(MqttDriverDown, ATakeoverIsNeverAnswered) {
  Dev d;
  ASSERT_TRUE(d.BringUp());
  d.port.Event(TPP_MQTT_EV_LOST, 0x8E);
  tpp_link_conn_event e;
  ASSERT_EQ(d.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_DOWN));
  d.port.now += 100000;
  d.Event(&e);
  EXPECT_EQ(d.port.connects, 1u);
  EXPECT_EQ(d.net.stats.stopped, 0x8Eu);
}

TEST(MqttDriverDown, AMessageThatBreaksTheReceiveMaximumEndsTheConnection) {
  Dev d;
  ASSERT_TRUE(d.BringUp());
  for (std::uint32_t i = 1; i <= 5; i++) {
    d.port.Message("tpp/link/dev-1/to-device", Bytes(30, 1),
                   i);  // 4 places, the link takes none
  }
  tpp_link_conn_event e;
  d.Event(&e);
  ASSERT_FALSE(d.port.disconnects.empty());
  EXPECT_EQ(d.port.disconnects.back(), 0x93u);
  EXPECT_FALSE(d.link.up);
}

TEST(MqttDriverDown, OptionsThatAreRefused) {
  const Dev small("dev-1", 19);
  EXPECT_EQ(small.rc, TPP_LINK_E_INVALID_ARGUMENT);
  const Dev bad_id("dev/1");
  EXPECT_EQ(bad_id.rc, TPP_LINK_E_INVALID_ARGUMENT);
  const Dev empty("");
  EXPECT_EQ(empty.rc, TPP_LINK_E_INVALID_ARGUMENT);
  const Dev ok("dev-1", 20);
  EXPECT_EQ(ok.rc, 0);
}

}  // namespace
