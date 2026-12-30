// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/world_setup.cc The setup of the world of two peers: the
 * bad links between them and the start of both peers; see world.h. @ingroup link_tests */
#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/rig/world.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {
namespace {
/// Slots of each bad link (units stored while delayed or held).
constexpr std::uint32_t kBadSlots = 256;
}  // namespace

/// A world for the options o, not started.
World::World(const RunOptions& o) : o_(o), unit_(UnitSize(o)) {}

/// Sends a unit of the side behind user to the other peer as an rx command. @return
/// TPP_LINK_OK
std::int32_t World::Deliver(void* user, const std::uint8_t* unit, std::uint32_t len) {
  const Side* me = static_cast<Side*>(user);
  Reply r;
  ++me->world->activity_;
  (void)me->world->Do(1 - me->index,
                      "rx " + std::to_string(me->world->now_) + " " + ToHex(unit, len),
                      &r);
  return TPP_LINK_OK;
}

/// Receives nothing: the world delivers units with rx commands. @return TPP_LINK_OK with
/// len 0
std::int32_t World::NoReceive(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {
  *len = 0;
  return TPP_LINK_OK;
}

/// Sets the bad link of side s up from the profile. @return false when it does not
/// initialise
bool World::Wire(int s) {
  Side& me = side_[s];
  me.world = this;
  me.index = s;
  me.slots.assign(kBadSlots, tpp_host_bad_slot{});
  me.data.assign(static_cast<std::size_t>(kBadSlots) * unit_, 0U);
  me.inner.struct_size = sizeof(me.inner);
  me.inner.abi_version = TPP_LINK_ABI_VERSION;
  me.inner.user = &me;
  me.inner.send = &World::Deliver;
  me.inner.receive = &World::NoReceive;
  me.inner.mtu = unit_;
  me.inner.flags = TPP_LINK_T_BOUNDARIES;  // an unordered datagram link: boundaries only,
                                           // so the CRC trailer and progress ACKs are on
  const tpp_soak::Profile& p = *o_.profile;
  tpp_host_bad_config bc = {};
  bc.inner = me.inner;
  bc.direction = TPP_HOST_BAD_SEND;
  bc.seed = tpp_soak::Mix(o_.seed * 2U + static_cast<std::uint64_t>(s) + 1U);
  bc.rates = p.rates;
  bc.delay_min_ms = p.delay_min_ms;
  bc.delay_max_ms = p.delay_max_ms;
  bc.reorder_hold_ms = p.hold_ms;
  bc.slots = me.slots.data();
  bc.slot_count = kBadSlots;
  bc.data = me.data.data();
  bc.data_len = static_cast<std::uint32_t>(me.data.size());
  bc.unit_max = unit_;
  return tpp_host_bad_init(&me.bad, &bc) == TPP_LINK_OK &&
         tpp_host_bad_ops(&me.bad, &me.ops) == TPP_LINK_OK;
}

/// Starts both peers and their bad links, inits them and brings them up. @return false
/// when one step fails (error() says why)
bool World::Start() {
  for (int s = 0; s < 2 && !dead_; ++s) {
    if (!side_[s].peer.Start(o_.cmd[s], s == 0 ? 'A' : 'B', o_.trace)) {
      error_ = side_[s].peer.error(), dead_ = true;
    } else if (!Wire(s)) {
      error_ = "the bad link did not initialise", dead_ = true;
    }
  }
  for (int s = 0; s < 2 && !dead_; ++s) {
    Reply r;
    const std::string init = std::string("init ") + (s == 0 ? "A " : "B ") +
                             std::to_string(unit_) + " 1 4 200 2 3 4 256 " +
                             std::to_string(o_.seed) + " " +
                             std::to_string(o_.stream_window[s]);
    if (Do(s, init, &r) && r.rc != TPP_LINK_OK) {
      error_ = "peer " + std::string(1, "AB"[s]) + " refused init with " +
               std::to_string(r.rc),
      dead_ = true;
    }
  }
  for (int s = 0; s < 2 && !dead_; ++s) {
    Reply r;
    (void)Do(s, "up " + std::to_string(now_), &r);
  }
  return !dead_;
}

}  // namespace tpp_interop
