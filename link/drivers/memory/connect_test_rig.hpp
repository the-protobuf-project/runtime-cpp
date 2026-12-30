// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/memory/connect_test_rig.hpp The rig of connect_test.cc: its constants, types and helpers, apart from its tests. @ingroup link_memory */
#ifndef LINK_DRIVERS_MEMORY_CONNECT_TEST_RIG_HPP_
#define LINK_DRIVERS_MEMORY_CONNECT_TEST_RIG_HPP_

#include <algorithm>
#include <cstdint>
#include <cstring>
#include "gtest/gtest.h"
#include "link/drivers/memory/connect.h"
#include "board.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

using tpp_test::Block;  ///< Short for tpp_test::Block.

/// The unit size of the wire.
constexpr std::uint32_t kMtu = 244;

/// A wire of two ends with the given facts, and the memory of a link for each end.
struct Wire {
  /// Makes the pair with flags, the facts of the transport.
  explicit Wire(std::uint32_t flags = TPP_LINK_T_BOUNDARIES) {
    tpp_host_pair_config c = {};
    c.mtu = kMtu;
    c.flags = flags;
    c.mem_ab = ab;
    c.mem_ab_len = sizeof ab;
    c.mem_ba = ba;
    c.mem_ba_len = sizeof ba;
    EXPECT_EQ(tpp_host_pair_init(&pair, &c), TPP_LINK_OK);
  }
  tpp_host_pair pair = {};                                                                  ///< The two ends.
  std::uint8_t ab[TPP_HOST_QUEUE_MEM(8, kMtu)] = {}, ba[TPP_HOST_QUEUE_MEM(8, kMtu)] = {};  ///< The memory of each direction.
};

/// The config of these tests: the memory MTU and the requirement asked for.
inline tpp_link_config Cfg(std::uint32_t required = 0) {
  tpp_link_config c = tpp_test::Config(required);
  c.mtu = kMtu;
  return c;
}

/// What the application learns of the session: the reason of the latest EV_LOST.
inline void OnEvent(void* user, const tpp_link_event* e) {
  if (e->code == TPP_LINK_EV_LOST) {
    *static_cast<std::int32_t*>(user) = e->arg;
  }
}

/// True when every byte of c is zero, as a failed factory must leave it.
inline bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

/// Both ends step until the handshake is over; false if it was not in 200 ms of virtual time.
inline bool Open(tpp_link_conn& a, tpp_link_conn& b, std::uint64_t& now) {
  for (const std::uint64_t end = now + 200; now < end; now++) {
    tpp_link_conn_step(&a, now, nullptr);
    tpp_link_conn_step(&b, now, nullptr);
    if (tpp_link_get_state(tpp_link_conn_link(&a)) == TPP_LINK_STATE_OPEN && tpp_link_get_state(tpp_link_conn_link(&b)) == TPP_LINK_STATE_OPEN) {
      return true;
    }
  }
  return false;
}

/// The nonce of the HELLO that waits at end 1 of the wire (bytes 2 to 5, little endian), 0 when none waits.
inline std::uint32_t Heard(tpp_host_pair& pair) {
  tpp_link_transport_ops ops;
  std::uint8_t unit[kMtu] = {};
  std::uint32_t len = 0;
  if (tpp_host_pair_ops(&pair, 1, &ops) != TPP_LINK_OK || ops.receive(ops.user, unit, sizeof unit, &len) != TPP_LINK_OK || len < 22) {
    return 0;
  }
  return static_cast<std::uint32_t>(unit[2]) | static_cast<std::uint32_t>(unit[3]) << 8 | static_cast<std::uint32_t>(unit[4]) << 16 |
         static_cast<std::uint32_t>(unit[5]) << 24;
}

/// A nonce source that gives 7 the first time, then the value of its end.
struct Source {
  std::uint32_t then;  ///< The nonce of the later calls.
  int calls = 0;       ///< The calls so far.
};
/// A nonce source that gives 7 at its first call, then the nonce the test set.
inline std::uint32_t Next(void* user) {
  Source* s = static_cast<Source*>(user);
  return ++s->calls == 1 ? 7U : s->then;
}

#endif  // LINK_DRIVERS_MEMORY_CONNECT_TEST_RIG_HPP_
