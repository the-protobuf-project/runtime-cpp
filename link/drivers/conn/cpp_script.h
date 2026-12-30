// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/cpp_script.h The scripted driver of the C++ events tests
 * (events_test.cc, events_pair_test.cc): the Script of hooks_script.h behind a Storage,
 * filled as a driver's attach function and factory do (the transport bound, the hooks
 * given, then detail::Adopt), and a wire that hands every unit sent to the peer's queue.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_CPP_SCRIPT_H_
#define TPP_LINK_DRIVERS_CONN_CPP_SCRIPT_H_

#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/drivers/conn/hooks_script.h"
#include "link/drivers/conn/make.hpp"

namespace events_cpp {

using namespace hooks_test;  // NOLINT: the names of the scripted driver

/// The sizes of every link here: units of 244 bytes.
inline constexpr tpp::link::Limits kLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64};

/// A script that also hands each unit it sends to the queue of a peer, when it has one.
struct Wired : Script {
  Wired* peer = nullptr;  ///< The script of the other end, or null.
};

/// The send of the transport: records the unit and queues it for the peer. @param user
/// the device @param unit the unit @param len the bytes at unit @return TPP_LINK_OK
inline std::int32_t SendTo(void* user, const std::uint8_t* unit, std::uint32_t len) {
  Wired& w = static_cast<Wired&>(*static_cast<Script*>(user));
  w.sent.emplace_back(unit, unit + len);
  if (w.peer != nullptr) {
    w.peer->Rx(Unit(unit, unit + len));
  }
  return TPP_LINK_OK;
}

/// The state of a nonce source of the tests (Config::nonce has no user): it gives value +
/// the calls so far, or 0 while value is 0.
struct Counter {
  /** @{ */ std::uint32_t value, calls;
  /**< What the source gives, and how often it was asked. */ /** @} */
};
/// The state of the two sources, Next<0> and Next<1>; a Device resets its own.
inline Counter g_source[2] = {{1000, 0}, {5000, 0}};
/// The source number N. @return the source number N
template <int N> std::uint32_t Next() {
  Counter& s = g_source[N];
  return s.value == 0 ? 0U : s.value + s.calls++;
}

/// One end for a test: a conn over a script: a Storage filled as a C++ factory does, with
/// the hooks (may be null) and the source number n (-1: none).
struct Device {
  /// Builds the storage; the connection is conn. @param n the number of the device, 0 or
  /// 1 @param hooks the hooks
  Device(int n, const tpp_link_conn_hooks* hooks) {
    if (n >= 0) {
      g_source[n] = n == 0 ? Counter{1000, 0} : Counter{5000, 0};
    }
    tpp::link::Config config{.names = {.count = 4, .digest = 0xBEEF},
                             .schema_digest = 0x1234,
                             .codecs = {tpp::link::Codec::Protobuf},
                             .nonce = n < 0    ? nullptr
                                      : n == 0 ? Next<0>
                                               : Next<1>};
    tpp_link_conn& c = storage.bare();
    const tpp_link_transport_ops ops = {sizeof ops,
                                        TPP_LINK_ABI_VERSION,
                                        static_cast<Script*>(&script),
                                        SendTo,
                                        Receive,
                                        244,
                                        kFacts};
    tpp_link_conn_bind(&c, &ops, nullptr, 0);
    Script* self = &script;
    std::memcpy(c.slot.bytes, &self, sizeof self);
    tpp_link_conn_hook(&c, hooks);
    auto made = tpp::link::detail::Adopt(storage, config, nullptr, 0, nullptr);
    EXPECT_TRUE(made);
    if (made) {
      conn = made.value();
    }
  }
  /// Ends the link, then lets go of the peer (its script may end first).
  ~Device() {
    conn.close();
    if (script.peer != nullptr) {
      script.peer->peer = nullptr;
    }
    script.peer = nullptr;
  }
  /// Not copyable: the scripts point at each other.
  Device(const Device&) = delete;
  /// Not assignable.
  Device& operator=(const Device&) = delete;
  /// The state of the session. @return the state of the session
  tpp::link::State State() {
    return conn->state();
  }
  /// The unit size that the link uses now. @return the unit size that the link uses now
  std::uint16_t Mtu() {
    return conn->handle()->session.mtu;
  }
  /// The nonce of the latest HELLO this end sent, 0 when it sent none. @return the nonce
  /// of the latest HELLO this end sent, 0 when it sent none
  std::uint32_t Hello() {
    return script.sent.empty() ? 0U : HelloNonce(script.sent.back());
  }
  Wired script;                         ///< The driver.
  tpp::link::Storage<kLimits> storage;  ///< The storage; the script must outlive it.
  tpp::link::Connection conn;           ///< The connection.
};

}  // namespace events_cpp

#endif  // TPP_LINK_DRIVERS_CONN_CPP_SCRIPT_H_
