// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/mqtt/tests/pump_cross_test.cc Connection::pump over the MQTT driver, with the broker's PUBLISH arriving before each call that the pump makes to the port: the C++ twin of step_cross_test.cc
 * (api.md section 7.1, link#22). A unit that an events call read is handed to the link, and its PUBACK sent, before pump returns; the wait never sleeps while a unit waits. @ingroup link_mqtt */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/mqtt/tests/fake_port.hpp"
#include "link/drivers/mqtt/mqtt.hpp"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using mqtt_test::FakePort;

constexpr Limits kLimits{.max_packet = 996, .mtu = 1000, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
constexpr std::uint32_t kPid = 7;  ///< The packet identifier of the broker's PUBLISH.

/// One run: a device over the scripted port, whose events hook and port calls are watched.
struct Crossing {
  FakePort port;                                                         ///< The scripted port.
  tpp_mqtt_ops orig = {};                                                ///< Its table before the wrappers.
  mqtt::Device<1000, 4> memory;                                          ///< The memory of the device end.
  Storage<kLimits> storage;                                              ///< The storage of the link.
  int calls = 0;                                                         ///< The calls of next since the pump began.
  int at = 0;                                                            ///< The call that the PUBLISH arrives before (0: none).
  bool by_events = false;                                                ///< An events call of the conn read it.
  std::int32_t (*driver_events)(void*, tpp_link_conn_event*) = nullptr;  ///< The events hook of the driver.
  bool in_events = false;                                                ///< Inside the events hook now.
  int slept_on_unit = 0;                                                 ///< Calls of the port's wait that came while the ring held an entry.
};
Crossing* g = nullptr;
tpp_link_conn_hooks g_hooks;  ///< The hooks of the driver with the events hook watched.

/// The port's next event: at the call the test picked, the peer's packet arrives, and whether that was during the events hook is kept.
std::int32_t Next(void* u, tpp_mqtt_event* e) {
  if (++g->calls == g->at) {
    g->port.Message("tpp/link/dev-1/to-device", std::vector<std::uint8_t>(20, 0), kPid);
    g->by_events = g->in_events;
  }
  return g->orig.next(u, e);
}

/// The driver's events hook, marked while it runs.
std::int32_t Events(void* slot, tpp_link_conn_event* ev) {
  g->in_events = true;
  const std::int32_t rc = g->driver_events(slot, ev);
  g->in_events = false;
  return rc;
}

/// A wait that counts the times the pump slept with a unit ready.
std::int32_t Wait(void*, std::uint64_t) {
  g->slept_on_unit += g->memory.net.count != 0 ? 1 : 0;
  return 0;
}

/// What a run left.
struct Left {
  int calls;                               ///< The calls of next in the measured pump.
  bool by_events;                          ///< An events call read the PUBLISH.
  std::vector<std::uint32_t> acked;        ///< The PUBACKs sent when pump returned.
  std::uint32_t held;                      ///< The entries in the ring then.
  int slept_on_unit;                       ///< The sleeps of the wait with a unit in the ring.
  std::vector<std::uint32_t> acked_later;  ///< The PUBACKs sent after one more pump.
};

/// Plays the script to the pump of stage (2: the SUBACK, the UP, the first HELLO; 3: the HELLO timer) with the PUBLISH before call at of it.
Left Play(int stage, int at) {
  Crossing c;
  g = &c;
  c.orig = c.port.ops;
  c.port.ops.next = Next;
  c.port.ops.wait = Wait;
  auto made = mqtt::Connect(c.storage, c.memory, c.port.ops, "dev-1", kConfig, {.broker = "x"});
  EXPECT_TRUE(made);
  const Connection conn = made.value();
  tpp_link_conn& raw = c.storage.conn();
  g_hooks = *raw.hooks;
  c.driver_events = g_hooks.events;
  g_hooks.events = Events;
  raw.hooks = &g_hooks;
  c.port.Connack(10);
  (void)conn.pump(1000);  // connect, CONNACK, SUBSCRIBE
  c.port.Event(TPP_MQTT_EV_SUBACK, 1);
  if (stage == 3) {
    (void)conn.pump(1000);  // SUBACK, UP, the first HELLO
  }
  c.calls = 0;
  c.at = at;
  const std::uint64_t next = conn.pump(stage == 3 ? 1500 : 1000);
  Left left = {c.calls, c.by_events, c.port.acked, c.memory.net.count, 0, {}};
  (void)conn.wait(next);
  left.slept_on_unit = c.slept_on_unit;
  (void)conn.pump(stage == 3 ? 1501 : 1001);
  left.acked_later = c.port.acked;
  g = nullptr;
  return left;
}

TEST(MqttPumpCross, AUnitThatAnEventsCallReadIsHandedAndAcknowledgedBeforePumpReturns) {
  int by_events = 0;
  for (const int stage : {2, 3}) {
    const int k = Play(stage, 0).calls;
    ASSERT_GE(k, 3) << "stage " << stage;
    for (int at = 1; at <= k; at++) {
      const Left l = Play(stage, at);
      if (!l.by_events) {
        continue;
      }
      by_events++;
      EXPECT_EQ(l.acked, std::vector<std::uint32_t>{kPid})
          << "stage " << stage << ", the PUBLISH before call " << at << " of " << k << ": its PUBACK is not out";
      EXPECT_EQ(l.held, 0u) << "stage " << stage << ", call " << at;
    }
  }
  EXPECT_GE(by_events, 4);
}

TEST(MqttPumpCross, AWaitNeverSleepsWhileAUnitWaitsInTheRingAndOneMorePumpAcknowledgesIt) {
  for (const int stage : {2, 3}) {
    const int k = Play(stage, 0).calls;
    for (int at = 1; at <= k; at++) {
      const Left l = Play(stage, at);
      EXPECT_EQ(l.slept_on_unit, 0) << "stage " << stage << ", the PUBLISH before call " << at << " of " << k << ": the wait slept with a unit in the ring";
      EXPECT_EQ(l.acked_later, std::vector<std::uint32_t>{kPid}) << "stage " << stage << ", call " << at;
    }
  }
}

TEST(MqttPumpCross, TheWaitReturnsAtOnceWhileTheEventsHookHasReadAUnitIntoTheRing) {
  Crossing c;
  g = &c;
  c.port.ops.wait = Wait;
  auto made = mqtt::Connect(c.storage, c.memory, c.port.ops, "dev-1", kConfig, {.broker = "x"});
  ASSERT_TRUE(made);
  const Connection conn = made.value();
  c.port.Connack(10);
  (void)conn.pump(1000);
  c.port.Event(TPP_MQTT_EV_SUBACK, 1);
  (void)conn.pump(1000);  // up
  c.port.Message("tpp/link/dev-1/to-device", std::vector<std::uint8_t>(20, 0), kPid);
  tpp_link_conn& raw = c.storage.conn();
  tpp_link_conn_event ev;
  EXPECT_EQ(raw.hooks->events(raw.slot.bytes, &ev), 0);  // the hook reads the port into the ring and gives no event
  ASSERT_EQ(c.memory.net.count, 1u);
  EXPECT_TRUE(conn.wait(9000).ok());
  EXPECT_EQ(c.slept_on_unit, 0);
  (void)conn.pump(1001);
  EXPECT_EQ(c.port.acked, std::vector<std::uint32_t>{kPid});
  g = nullptr;
}

}  // namespace
