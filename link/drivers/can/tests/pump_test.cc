// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/pump_test.cc The conn step of the CAN driver over a
 * scripted port, with a frame of the peer arriving before each events call of one step
 * (api.md section 7.1, link#22): the events hook reads the port, and a frame that
 * completes a unit puts it in the hand-over, which only the pump after it hands to Link;
 * and the wait of the driver must not sleep while a unit waits in the hand-over or an UP
 * or a DOWN waits to be reported. @ingroup link_can */
#include <gtest/gtest.h>

#include <vector>

#include "link/drivers/can/tests/scripted_port.hpp"
#include "link/tests/support/support.h"

namespace {

constexpr std::uint32_t kUnit = 244;

/// A link over the CAN driver and a scripted port (the identifiers 0x100 sent, 0x101
/// received).
struct Wired {
  /// Makes the conn; rc is the code of the factory.
  Wired() : buffer(TPP_LINK_CAN_BUFFER_H(kUnit, 1)) {
    script.Attach(&port);
    cfg = tpp_test::Config(TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED);
    cfg.max_packet = kUnit - 4;
    cfg.mtu = kUnit;
    cfg.nonce = [](void*) -> std::uint32_t { return 5; };
    opt.struct_size = sizeof opt;
    opt.abi_version = TPP_LINK_ABI_VERSION;
    opt.port = &port;
    opt.state = &st;
    opt.buffer = buffer.data();
    opt.buffer_len = static_cast<std::uint32_t>(buffer.size());
    opt.tx_id = 0x100;
    opt.rx_id = 0x101;
    opt.unit = kUnit;
    opt.hand_over = 1;
    opt.txdl = 8;
    mem.assign((tpp_link_conn_memory_size(&cfg) + 7U) / 8U + 1U, 0U);
    rc = tpp_link_can_use(&conn, &opt, &cfg, mem.data(),
                          static_cast<std::uint32_t>(mem.size() * 8));
  }
  /// Closes the conn.
  ~Wired() {
    tpp_link_conn_close(&conn);
  }
  /// The frame of the peer that is a whole unit (a single frame of three bytes).
  void Peer() {
    script.Receive({0x03, 1, 2, 3});
  }
  can_test::Scripted script;         ///< The port's script.
  tpp_can port = {};                 ///< The port.
  tpp_link_can_state st = {};        ///< The state of the driver.
  std::vector<std::uint8_t> buffer;  ///< Its buffer.
  tpp_link_config cfg = {};          ///< The link's configuration.
  tpp_link_can_options opt = {};     ///< The options.
  std::vector<std::uint64_t> mem;    ///< The memory of the conn.
  tpp_link_conn conn = {};           ///< The conn.
  std::int32_t rc = -99;             ///< The code of the factory.
};

Wired* g_w = nullptr;  ///< The run in progress.
/// The calls of the events hook since the step began; the one the frame arrives before
/// (0: none).
int g_calls = 0, g_at = 0;
/// The events hook of the driver.
std::int32_t (*g_events)(void*, tpp_link_conn_event*) = nullptr;

/// The driver's events hook: at the call the test picked, the peer's frame arrives first.
std::int32_t Events(void* slot, tpp_link_conn_event* ev) {
  if (++g_calls == g_at) {
    g_w->Peer();
  }
  return g_events(slot, ev);
}

/// Plays a step that brings the link up, then one with the frame before events call at;
/// returns the events calls of the second, and whether the hand-over held a unit after
/// it.
int PlayStep(int at, bool* held) {
  Wired w;
  EXPECT_EQ(w.rc, 0);
  g_w = &w;
  tpp_link_conn_hooks hooks = *w.conn.hooks;
  g_events = hooks.events;
  hooks.events = Events;
  w.conn.hooks = &hooks;
  std::uint64_t next = 0;
  g_at = 0;
  (void)tpp_link_conn_step(&w.conn, 1000, &next);
  g_at = at;
  g_calls = 0;
  (void)tpp_link_conn_step(&w.conn, 1001, &next);
  *held = w.st.count != 0u;
  g_at = 0;
  g_w = nullptr;
  return g_calls;
}

TEST(CanStep, AUnitThatTheLastEventsCallReadIsHandedToLinkBeforeTheStepReturns) {
  bool held = false;
  const int k = PlayStep(0, &held);
  ASSERT_GE(k, 2);
  for (int at = 1; at <= k; at++) {
    PlayStep(at, &held);
    EXPECT_FALSE(held) << "the frame arrived before events call " << at << " of " << k
                       << " and its unit still waits in the hand-over";
  }
}

TEST(CanStep, TheWaitReturnsAtOnceWhileAUnitWaitsInTheHandOver) {
  Wired w;
  ASSERT_EQ(w.rc, 0);
  std::uint64_t next = 0;
  (void)tpp_link_conn_step(&w.conn, 1000, &next);
  EXPECT_EQ(tpp_link_conn_wait(&w.conn, 9000), 0);
  EXPECT_EQ(w.script.waits, 1) << "nothing waits: it sleeps";
  w.Peer();
  tpp_link_conn_event ev;
  EXPECT_EQ(
      w.conn.hooks->events(w.conn.slot.bytes, &ev),
      0);  // the hook reads the frame: its unit is in the hand-over and no event is given
  ASSERT_EQ(w.st.count, 1u);
  EXPECT_EQ(tpp_link_conn_wait(&w.conn, 9000), 0);
  EXPECT_EQ(w.script.waits, 1) << "a unit waits: it does not sleep";
}

TEST(CanStep, TheWaitReturnsAtOnceWhileAnUpEventWaits) {
  Wired w;
  ASSERT_EQ(w.rc, 0);  // up at the start: the UP is to report
  EXPECT_EQ(tpp_link_conn_wait(&w.conn, 9000), 0);
  EXPECT_EQ(w.script.waits, 0);
}

}  // namespace
