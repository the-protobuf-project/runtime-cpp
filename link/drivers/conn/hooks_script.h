// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/hooks_script.h The scripted driver of the hook tests
 * (hooks_test.cc, step_events_test.cc): a queue in which events and received units keep
 * their order, a recorded wait, a nonce source and a conn built over them as a driver's
 * connect does. Only for those tests. @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_HOOKS_SCRIPT_H_
#define TPP_LINK_DRIVERS_CONN_HOOKS_SCRIPT_H_

#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/conn/conn.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace hooks_test {

using Unit = std::vector<std::uint8_t>;  ///< The bytes of one unit.

/// The facts of the scripted transport: units arrive whole.
constexpr std::uint32_t kFacts = TPP_LINK_T_BOUNDARIES;

/// The driver. events() gives none while a unit is first in line and receive() gives none
/// while an event is, as 7.1 asks of a driver that keeps both in one queue.
struct Script {
  /// One entry of the queue: an event or a unit.
  struct Rec {
    bool is_event;              ///< Which of the two it is.
    tpp_link_conn_event event;  ///< The event, when is_event.
    Unit unit;                  ///< The unit, otherwise.
  };
  std::deque<Rec> queue;   ///< What the driver has, in order.
  std::vector<Unit> sent;  ///< The units the conn sent.
  /// "up", "down", "unit" (events) and "rx" (a unit received), in the order they
  /// happened.
  std::vector<std::string> log;
  /** @{ */ int event_calls = 0, wait_calls = 0, wake_calls = 0;
  /**< How often the hooks were called. */ /** @} */
  /// The time of the latest wait.
  std::uint64_t last_wait = 0;
  /** @{ */ std::int32_t wait_result = TPP_LINK_OK, event_error = 0;
  /**< What wait answers; an error that events answers (0: none). */ /** @} */
  /// What wake answers.
  std::int32_t wake_result = TPP_LINK_OK;
  /** @{ */ std::uint32_t nonce_value = 1000, nonce_calls = 0;
  /**< The source gives nonce_value + the number of calls so far, or 0 while nonce_value
   * is 0. */ /** @} */
  /// Queues an event. @param kind the TPP_LINK_CONN_EV_* kind @param unit the unit size
  /// of an UP
  void Event(std::uint32_t kind, std::uint32_t unit = 0) {
    queue.push_back({true, {kind, unit}, {}});
  }
  /// Queues a received unit. @param u the unit
  void Rx(const Unit& u) {
    queue.push_back({false, {}, u});
  }
};

/// The script in the slot of a conn (the state that the hooks are given). @param state
/// the slot of the conn @return the script in the slot of a conn (the state that the
/// hooks are given)
inline Script& Of(void* state) {
  Script* s;
  std::memcpy(&s, state, sizeof s);
  return *s;
}

/// The send of the transport: records the unit. @param user the script @param unit the
/// unit @param len the bytes at unit @return TPP_LINK_OK
inline std::int32_t Send(void* user, const std::uint8_t* unit, std::uint32_t len) {
  static_cast<Script*>(user)->sent.emplace_back(unit, unit + len);
  return TPP_LINK_OK;
}

/// The receive of the transport: the unit first in line, or none while an event is.
/// @param user the script @param buf receives the unit @param cap the size of buf
/// @param len receives its length @return TPP_LINK_OK
inline std::int32_t Receive(void* user, std::uint8_t* buf, std::uint32_t cap,
                            std::uint32_t* len) {
  Script& s = *static_cast<Script*>(user);
  *len = 0;
  if (s.queue.empty() || s.queue.front().is_event) {
    return TPP_LINK_OK;
  }
  const Unit u = s.queue.front().unit;
  s.queue.pop_front();
  s.log.push_back("rx");
  *len = static_cast<std::uint32_t>(u.size() < cap ? u.size() : cap);
  std::memcpy(buf, u.data(), *len);
  return TPP_LINK_OK;
}

/// The events hook: the event first in line, none while a unit is. @param state the slot
/// of the conn @param event receives the event @return 1 and the event, or 0 for none now
inline std::int32_t Events(void* state, tpp_link_conn_event* event) {
  Script& s = Of(state);
  ++s.event_calls;
  if (s.event_error != 0) {
    return s.event_error;
  }
  if (s.queue.empty() || !s.queue.front().is_event) {
    return 0;
  }
  *event = s.queue.front().event;
  s.queue.pop_front();
  s.log.push_back(event->kind == TPP_LINK_CONN_UP     ? "up"
                  : event->kind == TPP_LINK_CONN_DOWN ? "down"
                                                      : "unit");
  return 1;
}

/// The wait hook: records the time and answers wait_result. @param state the slot of the
/// conn @param until_ms the time to wake at the latest @return wait_result
inline std::int32_t Wait(void* state, std::uint64_t until_ms) {
  Script& s = Of(state);
  ++s.wait_calls;
  s.last_wait = until_ms;
  return s.wait_result;
}

/// The wake hook: counts the call and answers wake_result. @param state the slot of the
/// conn @return wake_result
inline std::int32_t Wake(void* state) {
  Script& s = Of(state);
  ++s.wake_calls;
  return s.wake_result;
}

/// The nonce source of the configuration; its user is the script. @param user the script
/// @return the next nonce, 0 while nonce_value is 0
inline std::uint32_t Source(void* user) {
  Script& s = *static_cast<Script*>(user);
  return s.nonce_value == 0 ? 0U : s.nonce_value + s.nonce_calls++;
}

/// A table with both hooks.
inline const tpp_link_conn_hooks kBoth = {sizeof(tpp_link_conn_hooks),
                                          TPP_LINK_ABI_VERSION, Events, Wait, nullptr};
/// A table with the three hooks.
inline const tpp_link_conn_hooks kAll = {sizeof(tpp_link_conn_hooks),
                                         TPP_LINK_ABI_VERSION, Events, Wait, Wake};
/// A table with a wait hook only.
inline const tpp_link_conn_hooks kWaitOnly = {
    sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, nullptr, Wait, nullptr};

/// The configuration of every conn here: no requirement, unit 244, the script's source.
/// @param s the script @return the configuration of every conn here
inline tpp_link_config Cfg(Script& s) {
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  c.nonce = Source;
  c.user = &s;
  return c;
}

/// The nonce of a HELLO unit: bytes 2 to 5, little endian (spec.md section 3.4). @param u
/// the HELLO unit @return the nonce of a HELLO unit
inline std::uint32_t HelloNonce(const Unit& u) {
  return u.size() < 6
             ? 0U
             : static_cast<std::uint32_t>(u[2]) | static_cast<std::uint32_t>(u[3]) << 8 |
                   static_cast<std::uint32_t>(u[4]) << 16 |
                   static_cast<std::uint32_t>(u[5]) << 24;
}

/// One conn over a script for a test, begun, bound, hooked (hooks may be null) and
/// finished as a driver's connect does; closed at the end.
struct Rig {
  /// Builds the conn with the given hooks. @param hooks the hooks of the conn
  explicit Rig(const tpp_link_conn_hooks* hooks) : mem(tpp_link_conn_memory_size(&cfg)) {
    EXPECT_EQ(tpp_link_conn_begin(&conn, &cfg, 244, kFacts, nullptr, nullptr, mem.data(),
                                  mem.size()),
              TPP_LINK_OK);
    const tpp_link_transport_ops ops = {
        sizeof ops, TPP_LINK_ABI_VERSION, &script, Send, Receive, 244, kFacts};
    tpp_link_conn_bind(&conn, &ops, nullptr, 0);
    Script* self = &script;
    std::memcpy(conn.slot.bytes, &self, sizeof self);
    tpp_link_conn_hook(&conn, hooks);
    EXPECT_EQ(tpp_link_conn_finish(&conn), TPP_LINK_OK);
  }
  /// Closes the conn.
  ~Rig() {
    tpp_link_conn_close(&conn);
  }
  /// The state of the link. @return the state of the link
  std::uint32_t State() {
    return tpp_link_get_state(tpp_link_conn_link(&conn));
  }
  /// The unit size that the link uses now. @return the unit size that the link uses now
  std::uint16_t Mtu() {
    return tpp_link_conn_link(&conn)->session.mtu;
  }
  Script script;                      ///< The driver.
  tpp_link_config cfg = Cfg(script);  ///< The configuration.
  tpp_test::Block mem;                ///< The memory of the conn.
  tpp_link_conn conn = {};            ///< The conn.
};

}  // namespace hooks_test

#endif  // TPP_LINK_DRIVERS_CONN_HOOKS_SCRIPT_H_
