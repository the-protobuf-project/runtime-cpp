// The step of the conn layer over the MQTT driver, with the broker's PUBLISH arriving before each call that the step makes to the port (api.md section 7.1, link#22).
// Two rules: a unit that an events call read is handed to the link, and its PUBACK sent, before the step returns (a pump is the last call of a step); and the wait of the
// driver never sleeps while a unit waits in the hand-over ring. The port is scripted: no socket, no clock.
#include <gtest/gtest.h>

#include <vector>

#include "link/drivers/mqtt/driver_rig.hpp"

namespace {

using namespace mqtt_test;

constexpr std::uint32_t kPid = 7;  ///< The packet identifier of the broker's PUBLISH.

/// One run: a device over the scripted port, whose events hook, port calls and wait are watched.
struct Crossing {
  Dev dev;                      ///< The device end.
  tpp_mqtt_ops port = {};       ///< The scripted port as it was before the wrappers.
  tpp_link_conn_hooks hooks = {};  ///< The hooks of the driver, with the events hook watched.
  tpp_link_conn_hooks driver = {};  ///< The hooks of the driver as they were.
  int calls = 0;                ///< The calls of the port's next since the step began.
  int at = 0;                   ///< The call that the PUBLISH arrives before (0: it does not).
  bool in_events = false;       ///< Inside the events hook now.
  bool by_events = false;       ///< The PUBLISH was read by a call of the events hook.
  int slept_on_unit = 0;        ///< Calls of the port's wait that came while the ring held an entry.
};
Crossing* g = nullptr;

std::int32_t Next(void* u, tpp_mqtt_event* e) {
  if (++g->calls == g->at) {
    g->dev.port.Message("tpp/link/dev-1/to-device", Bytes(20, 0), kPid);  // the peer's packet arrives now
    g->by_events = g->in_events;
  }
  return g->port.next(u, e);
}

std::int32_t Events(void* slot, tpp_link_conn_event* ev) {
  g->in_events = true;
  const std::int32_t rc = g->driver.events(slot, ev);
  g->in_events = false;
  return rc;
}

std::int32_t Wait(void*, std::uint64_t) {
  g->slept_on_unit += g->dev.net.count != 0 ? 1 : 0;
  return 0;
}

/// What a run left.
struct Left {
  int calls;                         ///< The calls of next in the measured step.
  bool by_events;                    ///< An events call read the PUBLISH.
  std::vector<std::uint32_t> acked;  ///< The PUBACKs sent after the step.
  std::uint32_t held;                ///< The entries in the ring after the step.
  int slept_on_unit;                 ///< The sleeps of the wait with a unit in the ring.
  std::vector<std::uint32_t> acked_later;  ///< The PUBACKs sent after one more step.
};

/// Plays the script to the step of stage (2: the SUBACK, the UP and the first HELLO; 3: the next step, the HELLO timer) with the PUBLISH before call at of that step.
Left Play(int stage, int at) {
  Crossing c;
  g = &c;
  c.port = c.dev.port.ops;
  c.driver = *c.dev.conn.hooks;
  c.hooks = c.driver;
  c.hooks.events = Events;
  c.dev.conn.hooks = &c.hooks;
  c.dev.port.ops.next = Next;
  c.dev.port.ops.wait = Wait;
  std::uint64_t next = 0;
  c.dev.port.Connack(10);
  tpp_link_conn_step(&c.dev.conn, 1000, &next);  // connect, CONNACK, SUBSCRIBE
  c.dev.port.Event(TPP_MQTT_EV_SUBACK, 1);
  if (stage == 3) {
    tpp_link_conn_step(&c.dev.conn, 1000, &next);  // SUBACK, UP, the first HELLO out
  }
  c.calls = 0;
  c.at = at;
  tpp_link_conn_step(&c.dev.conn, stage == 3 ? 1500 : 1000, &next);
  Left left = {c.calls, c.by_events, c.dev.port.acked, c.dev.net.count, 0, {}};
  (void)tpp_link_conn_wait(&c.dev.conn, next);
  left.slept_on_unit = c.slept_on_unit;
  tpp_link_conn_step(&c.dev.conn, stage == 3 ? 1501 : 1001, &next);
  left.acked_later = c.dev.port.acked;
  g = nullptr;
  return left;
}

TEST(MqttStepCross, AUnitThatAnEventsCallReadIsHandedAndAcknowledgedBeforeTheStepReturns) {
  int by_events = 0;
  for (int stage : {2, 3}) {
    const int k = Play(stage, 0).calls;
    ASSERT_GE(k, 3) << "stage " << stage;
    for (int at = 1; at <= k; at++) {
      const Left l = Play(stage, at);
      if (!l.by_events) continue;
      by_events++;
      EXPECT_EQ(l.acked, std::vector<std::uint32_t>{kPid}) << "stage " << stage << ", the PUBLISH before call " << at << " of " << k << ": its PUBACK is not out";
      EXPECT_EQ(l.held, 0u) << "stage " << stage << ", call " << at;
    }
  }
  EXPECT_GE(by_events, 4);  // the script reaches the last events call of both steps
}

}  // namespace
