// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/cpp_test.cc The C++ face of the MQTT driver (mqtt.hpp):
 * Connect and Use over a Storage, a host with its links, the refusals, the memory given
 * back by release. @ingroup link_mqtt */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/drivers/mqtt/tests/fake_port.hpp"
#include "link/drivers/mqtt/mqtt.hpp"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using mqtt_test::FakePort;

constexpr Limits kLimits{.max_packet = 996, .mtu = 1000, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

TEST(MqttCpp, ConnectConnectsAndReleaseGivesTheMemoryBack) {
  FakePort port;
  mqtt::Device<1000, 4> memory;
  Storage<kLimits> storage;
  auto c = mqtt::Connect(storage, memory, port.ops, "dev-7", kConfig, {.broker = "x"});
  ASSERT_TRUE(c);
  EXPECT_TRUE(c.value()->status().ok());
  c.value().pump(1000);
  EXPECT_EQ(port.connects, 1u);
  EXPECT_EQ(port.client_id, "dev-7");
  port.Connack();
  c.value().pump(1001);
  port.Event(TPP_MQTT_EV_SUBACK, 1);
  c.value().pump(1002);
  ASSERT_EQ(port.filters.size(), 1u);
  EXPECT_EQ(port.filters[0], "tpp/link/dev-7/to-device");
  EXPECT_EQ(memory.net.state, 3);  // up
  c.value().close();
  EXPECT_FALSE(c.value().open());
  EXPECT_FALSE(port.open);
  const auto again =
      mqtt::Connect(storage, memory, port.ops, "dev-7", kConfig, {.broker = "x"});
  EXPECT_TRUE(again);
}

TEST(MqttCpp, TheRefusalsLeaveTheStorageEmpty) {
  FakePort port;
  mqtt::Device<1000, 4> memory;
  Storage<kLimits> storage;
  EXPECT_EQ(mqtt::Connect(storage, memory, port.ops, "dev/7", kConfig, {.broker = "x"})
                .status(),
            Status::InvalidArgument);
  EXPECT_FALSE(storage.in_use());
  EXPECT_EQ(mqtt::Connect(storage, memory, port.ops, nullptr, kConfig, {.broker = "x"})
                .status(),
            Status::InvalidArgument);
  EXPECT_EQ(mqtt::Connect(storage, memory, port.ops, "dev-7", kConfig,
                          {.broker = "x", .unit = 19})
                .status(),
            Status::InvalidArgument);
  const tpp_mqtt_connack ca = {};
  EXPECT_EQ(mqtt::Connect(storage, memory, port.ops, "dev-7", kConfig,
                          {.broker = "x", .connack = &ca})
                .status(),
            Status::InvalidArgument);  // Use is for a client that connected
  EXPECT_EQ(
      mqtt::Use(storage, memory, port.ops, "dev-7", kConfig, {.broker = "x"}).status(),
      Status::InvalidArgument);
  EXPECT_FALSE(storage.in_use());
}

TEST(MqttCpp, UseTakesTheConnackOfAClientThatConnectedAndNeverConnectsAgain) {
  FakePort port;
  mqtt::Device<1000, 4> memory;
  Storage<kLimits> storage;
  tpp_mqtt_connack ca = {};
  ca.present = TPP_MQTT_HAS_RECEIVE_MAX;
  ca.receive_max = 8;
  auto c = mqtt::Use(storage, memory, port.ops, "dev-7", kConfig, {.connack = &ca});
  ASSERT_TRUE(c);
  c.value().pump(1000);
  EXPECT_EQ(port.connects, 0u);
  port.Event(TPP_MQTT_EV_SUBACK, 1);
  c.value().pump(1001);
  EXPECT_EQ(port.filters.size(), 1u);
  port.Event(TPP_MQTT_EV_LOST, 0);
  c.value().pump(1002);
  c.value().pump(900000);
  EXPECT_EQ(port.connects,
            0u);  // the application's client is the application's to connect
  c.value().close();
  EXPECT_TRUE(port.disconnects.empty());  // and not ours to close
}

TEST(MqttCpp, AHostSubscribesPerDeviceAndHandsOutLinksUntilTheTableIsFull) {
  FakePort port;
  mqtt::Host<2, 1000, 4> memory;
  const char* const devices[] = {"dev-a", "dev-b", "dev-c"};
  Storage<kLimits> sa, sb, sc;
  ASSERT_TRUE(
      mqtt::Start(memory, port.ops, {.broker = "x", .client_id = "host-1"}, devices, 3)
          .ok());
  EXPECT_EQ(mqtt::Link(sc, memory, "dev-z", kConfig).status(),
            Status::InvalidArgument);  // not in the list
  auto a = mqtt::Link(sa, memory, "dev-a", kConfig);
  auto b = mqtt::Link(sb, memory, "dev-b", kConfig);
  ASSERT_TRUE(a);
  ASSERT_TRUE(b);
  EXPECT_EQ(mqtt::Link(sc, memory, "dev-c", kConfig).status(),
            Status::WouldBlock);  // two links in the table
  a.value().close();
  const auto c =
      mqtt::Link(sc, memory, "dev-c", kConfig);  // the place of a is free again
  EXPECT_TRUE(c);
  b.value().pump(1000);
  EXPECT_EQ(port.client_id, "host-1");
}

}  // namespace
