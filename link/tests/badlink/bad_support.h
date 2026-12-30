// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/badlink/bad_support.h Test support of the bad link: fake inner transports and a fixture that owns the caller memory. @ingroup link_tests */
#ifndef HOST_BADLINK_BAD_SUPPORT_H_
#define HOST_BADLINK_BAD_SUPPORT_H_

#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/badlink/badlink.h"
#include "link/tests/support/host.h"

namespace host_test {

// Inner transport for the send side: records every unit with the time it was handed over.
struct Sink {                                                                       ///< Inner transport for the send side.
  static std::int32_t Send(void* u, const std::uint8_t* unit, std::uint32_t len) {  ///< Records the unit and the time it was handed over.
    Sink* s = static_cast<Sink*>(u);
    if (s->fail != 0) {
      return s->fail;
    }
    if (s->block) {
      return TPP_LINK_E_WOULD_BLOCK;
    }
    s->got.emplace_back(unit, unit + len);
    s->at.push_back(s->clock != nullptr ? *s->clock : 0);
    return TPP_LINK_OK;
  }
  static std::int32_t Receive(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {  ///< Nothing to receive.
    *len = 0;
    return TPP_LINK_OK;
  }
  tpp_link_transport_ops Ops(std::uint32_t flags = 0xF) {  ///< The ops of this sink; flags are the facts stated.
    tpp_link_transport_ops o = {};
    o.struct_size = sizeof(o);
    o.abi_version = TPP_LINK_ABI_VERSION;
    o.user = this;
    o.send = Send;
    o.receive = Receive;
    o.mtu = 64;
    o.flags = flags;
    return o;
  }
  std::vector<Bytes> got;                ///< Units received, in order.
  std::vector<std::uint64_t> at;         ///< Time of each (from clock).
  const std::uint64_t* clock = nullptr;  ///< The clock to read, or null.
  bool block = false;                    ///< Refuse with WOULD_BLOCK.
  std::int32_t fail = 0;                 ///< Fail with this negative code when not 0.
};

// Inner transport for the receive side: gives the queued units one by one.
struct Source {  ///< Inner transport for the receive side.
  /// Accepts and forgets.
  static std::int32_t Send(void*, const std::uint8_t*, std::uint32_t) {
    return TPP_LINK_OK;
  }
  static std::int32_t Receive(void* u, std::uint8_t* buf, std::uint32_t cap, std::uint32_t* len) {  ///< Gives the next queued unit; BUFFER_TOO_SMALL keeps it.
    Source* s = static_cast<Source*>(u);
    *len = 0;
    if (s->queue.empty()) {
      return TPP_LINK_OK;
    }
    const Bytes& f = s->queue.front();
    if (f.size() > cap) {
      return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    std::memcpy(buf, f.data(), f.size());
    *len = static_cast<std::uint32_t>(f.size());
    s->queue.pop_front();
    return TPP_LINK_OK;
  }
  tpp_link_transport_ops Ops() {  ///< The ops of this source.
    tpp_link_transport_ops o = {};
    o.struct_size = sizeof(o);
    o.abi_version = TPP_LINK_ABI_VERSION;
    o.user = this;
    o.send = Send;
    o.receive = Receive;
    o.mtu = 64;
    o.flags = 0;
    return o;
  }
  std::deque<Bytes> queue;  ///< Units to hand out.
};

// The bad link with its slots and data block.
struct Bad {  ///< The bad link with its slots and data block.
  /// Prepare the config (set delay and hold fields, then Init).
  Bad(const tpp_link_transport_ops& inner, std::uint32_t direction, std::uint64_t seed, tpp_host_bad_rates rates, std::uint32_t slot_count = 64,
      std::uint32_t unit_max = 64)
      : slots(slot_count), data(static_cast<std::size_t>(slot_count) * unit_max) {
    tpp_host_bad_config c = {};
    c.inner = inner;
    c.direction = direction;
    c.seed = seed;
    c.rates = rates;
    c.slots = slots.data();
    c.slot_count = slot_count;
    c.data = data.data();
    c.data_len = static_cast<std::uint32_t>(data.size());
    c.unit_max = unit_max;
    cfg = c;
  }
  // Start it with the delay and hold settings in cfg; call after setting them.
  void Init() {  ///< Start the bad link and take its ops.
    ASSERT_EQ(tpp_host_bad_init(&bad, &cfg), TPP_LINK_OK);
    ASSERT_EQ(tpp_host_bad_ops(&bad, &ops), TPP_LINK_OK);
  }
  /// Send one unit through the ops.
  std::int32_t Send(const Bytes& u) {
    return ops.send(ops.user, u.data(), static_cast<std::uint32_t>(u.size()));
  }
  tpp_host_bad_counters Stats() const {  ///< Copy of the counters.
    tpp_host_bad_counters c = {};
    tpp_host_bad_stats(&bad, &c);
    return c;
  }
  std::vector<tpp_host_bad_slot> slots;  ///< Slot array.
  Bytes data;                            ///< Data block.
  tpp_host_bad_config cfg = {};          ///< Configuration.
  tpp_host_bad bad = {};                 ///< The bad link.
  tpp_link_transport_ops ops = {};       ///< The wrapped ops.
};

}  // namespace host_test

#endif  // HOST_BADLINK_BAD_SUPPORT_H_
