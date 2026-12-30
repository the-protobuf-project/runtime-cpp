// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/test/pump_test.cc Connection::pump over the Bluetooth binding with a unit of the central arriving before each events call of one pump (api.md section 7.1, link#22): the events hook
 * gives no event while a unit is first in the queue and keeps it in its hand-over, so the last call of a pump must not be an events call, or the unit waits for the next
 * timer. The wait of the binding already returns at once for a unit in hand (tpp_bt_ready); the pump after the last events call is what this test needs. @ingroup link_bluetooth */
#include <cstdint>
#include <cstring>

#include "link/drivers/bluetooth/binding.h"
#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/drivers/bluetooth/test/rig.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using bttest::Unit;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

int g_calls = 0;                                                  ///< The calls of the events hook since the pump began.
int g_at = 0;                                                     ///< The call that the unit of the central arrives before (0: none).
std::int32_t (*g_events)(void*, tpp_link_conn_event*) = nullptr;  ///< The events hook of the binding.

/// The binding's events hook: at the call the test picked, the central's unit arrives first.
std::int32_t Events(void* slot, tpp_link_conn_event* ev) {
  if (++g_calls == g_at) {
    btfake::Stack::Get().Write(Unit(30));  // the central's unit is queued by the stack now
    btfake::Stack::Get().Flush();
  }
  return g_events(slot, ev);
}

/// The tests of Connection::pump with a unit arriving before each events call.
class BtPump : public bttest::BtTest {
 protected:
  /// Plays one run: a connected central, the pump that brings the link up, then a pump with the unit before events call at of it. Returns the calls of the events hook in that
  /// pump, and *held says whether the binding still held a unit when the pump returned.
  int Run(int at, bool* held) {
    fake.Reset();
    bluetooth::Memory<> memory;  // declared first: it ends last
    Storage<kLimits> storage;
    auto made = bluetooth::Connect(storage, memory, "pump-test", kConfig);
    EXPECT_TRUE(made);
    const Connection c = made.value();
    Arrive();
    tpp_link_conn& raw = storage.conn();
    tpp_link_conn_hooks hooks = *raw.hooks;
    g_events = hooks.events;
    hooks.events = Events;
    raw.hooks = &hooks;
    g_calls = g_at = 0;
    (void)c.pump(1000);  // the UP, the HELLO
    g_at = at;
    g_calls = 0;
    (void)c.pump(1001);
    const int calls = g_calls;
    tpp_bt_binding* b = nullptr;
    std::memcpy(static_cast<void*>(&b), raw.slot.bytes, sizeof(tpp_bt_binding*));  // the slot keeps a pointer to the binding
    *held = b->pend != 0u;
    g_at = 0;
    c.close();
    return calls;
  }
};

TEST_F(BtPump, AUnitThatTheLastEventsCallFoundFirstInTheQueueIsReceivedBeforePumpReturns) {
  bool held = false;
  const int k = Run(0, &held);
  ASSERT_GE(k, 2);
  for (int at = 1; at <= k; at++) {
    Run(at, &held);
    EXPECT_FALSE(held) << "the unit arrived before events call " << at << " of " << k << " and is still in the hand-over of the binding";
  }
}

}  // namespace
