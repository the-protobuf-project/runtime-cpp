// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/step_cross_test.cc The step of the conn layer over the
 * MQTT driver, with the broker's PUBLISH arriving before each call that the step makes to
 * the port (api.md section 7.1, link#22). Two rules: a unit that an events call read is
 * handed to the link, and its PUBACK sent, before the step returns (a pump is the last
 * call of a step); and the wait of the driver never sleeps while a unit waits in the
 * hand-over ring. The port is scripted: no socket, no clock. @ingroup link_mqtt */
#include <gtest/gtest.h>

#include <vector>

#include "link/drivers/mqtt/tests/driver_rig.hpp"
#include "step_cross_test_rig.hpp"

namespace {
TEST(MqttStepCross,
     AUnitThatAnEventsCallReadIsHandedAndAcknowledgedBeforeTheStepReturns) {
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
          << "stage " << stage << ", the PUBLISH before call " << at << " of " << k
          << ": its PUBACK is not out";
      EXPECT_EQ(l.held, 0u) << "stage " << stage << ", call " << at;
    }
  }
  EXPECT_GE(by_events, 4);  // the script reaches the last events call of both steps
}

TEST(MqttStepCross,
     AWaitNeverSleepsWhileAUnitWaitsInTheRingAndOneMoreStepAcknowledgesIt) {
  for (const int stage : {2, 3}) {
    const int k = Play(stage, 0).calls;
    for (int at = 1; at <= k; at++) {
      const Left l = Play(stage, at);
      EXPECT_EQ(l.slept_on_unit, 0)
          << "stage " << stage << ", the PUBLISH before call " << at << " of " << k
          << ": the wait slept with a unit in the ring";
      EXPECT_EQ(l.acked_later, std::vector<std::uint32_t>{kPid})
          << "stage " << stage << ", call " << at;
    }
  }
}

int g_waits = 0;  ///< The calls of the port's wait.

/// A device that is up over a port whose wait is counted.
struct Idle {
  /// Brings the device up and counts the waits of the port.
  Idle() {
    EXPECT_TRUE(dev.BringUp());
    dev.port.ops.wait = [](void*, std::uint64_t) {
      ++g_waits;
      return 0;
    };
    g_waits = 0;
  }
  /// The wait of the conn, and whether it reached the port.
  bool Slept() {
    g_waits = 0;
    EXPECT_EQ(tpp_link_conn_wait(&dev.conn, 9000), 0);
    return g_waits != 0;
  }
  Dev dev;  ///< The device end.
};

TEST(MqttStepCross, TheWaitReturnsAtOnceWhileAUnitIsInTheRing) {
  Idle i;
  EXPECT_TRUE(i.Slept());  // nothing waits: it sleeps
  i.dev.port.Message("tpp/link/dev-1/to-device", Bytes(20, 0), kPid);
  tpp_link_conn_event e;
  EXPECT_EQ(i.dev.Event(&e), 0);  // the hook reads it into the ring and gives no event
  ASSERT_EQ(i.dev.net.count, 1u);
  EXPECT_FALSE(i.Slept());
  Bytes b;
  EXPECT_EQ(i.dev.Receive(&b), 0);  // the link takes it: the PUBACK goes
  EXPECT_EQ(b.size(), 20u);
  EXPECT_EQ(i.dev.port.acked, std::vector<std::uint32_t>{kPid});
  EXPECT_TRUE(i.Slept());
}

TEST(MqttStepCross, TheWaitReturnsAtOnceWhileTheLastCallOfAPumpHasReadAUnitIntoTheRing) {
  Idle i;
  i.dev.port.Message("tpp/link/dev-1/to-device", Bytes(20, 0), kPid);
  EXPECT_EQ(i.dev.Send(30), 0);  // the send of a pump reads the port too, after the
                                 // receive of that pump: the unit waits in the ring
  ASSERT_EQ(i.dev.net.count, 1u);
  EXPECT_TRUE(i.dev.port.acked.empty());
  EXPECT_FALSE(i.Slept());
}

TEST(MqttStepCross, TheWaitReturnsAtOnceWhileADownEventWaits) {
  Idle i;
  i.dev.port.Event(TPP_MQTT_EV_LOST, 0x8D);
  Bytes b;
  EXPECT_EQ(i.dev.Receive(&b),
            0);  // a pass of the driver sees the loss: a DOWN is to report
  EXPECT_FALSE(i.Slept());
  tpp_link_conn_event e;
  ASSERT_EQ(i.dev.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_DOWN));
}

TEST(MqttStepCross, TheWaitReturnsAtOnceWhileAnUpEventWaits) {
  Dev d;
  tpp_link_conn_event e;
  d.Event(&e);
  d.port.Connack(10);
  d.Event(&e);
  d.port.Event(TPP_MQTT_EV_SUBACK, 1);
  d.port.ops.wait = [](void*, std::uint64_t) {
    ++g_waits;
    return 0;
  };
  g_waits = 0;
  Bytes b;
  EXPECT_EQ(
      d.Receive(&b),
      0);  // a pass of the driver sees the SUBACK: the link is up and an UP is to report
  EXPECT_EQ(tpp_link_conn_wait(&d.conn, 9000), 0);
  EXPECT_EQ(g_waits, 0);
  ASSERT_EQ(d.Event(&e), 1);
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_LINK_CONN_UP));
}

}  // namespace
