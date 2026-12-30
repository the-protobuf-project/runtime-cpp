// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/rig_setup.cc Starting and ending a lockstep run: the
 * peers, the bad links, reboots and counters; see rig.h. @ingroup link_tests */
#include "link/tests/interop/rig/rig.h"

#include "link/tests/interop/peer/lp.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {
namespace {
/// Slots of each bad link (units stored while delayed or held).
constexpr std::uint32_t kBadSlots = 256;
}  // namespace

/// Sends a unit of the side behind user to the other peer as an rx command. @return
/// TPP_LINK_OK
std::int32_t Rig::Deliver(void* user, const std::uint8_t* unit, std::uint32_t len) {
  const Side* me = static_cast<Side*>(user);
  Reply r;
  ++me->rig->activity_;
  (void)me->rig->Cmd(1 - me->index,
                     "rx " + std::to_string(me->rig->now_) + " " + ToHex(unit, len), &r);
  return TPP_LINK_OK;
}

/// Receives nothing: the rig delivers units with rx commands. @return TPP_LINK_OK with
/// len 0
std::int32_t Rig::NoReceive(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {
  *len = 0;
  return TPP_LINK_OK;
}

/// Starts both peers, their bad links, inits them and brings them up. @return false when
/// one step fails (the ledger says why)
bool Rig::Setup() {
  const tpp_soak::Profile& p = *o_.profile;
  for (int s = 0; s < 2; ++s) {
    Side& me = side_[s];
    me.rig = this;
    me.index = s;
    if (!me.peer.Start(o_.cmd[s], s == 0 ? 'A' : 'B', o_.trace)) {
      ledger.Fail("%s", me.peer.error().c_str());
      dead_ = true;
      return false;
    }
    me.slots.assign(kBadSlots, tpp_host_bad_slot{});
    me.data.assign(static_cast<std::size_t>(kBadSlots) * unit_, 0U);
    me.inner.struct_size = sizeof(me.inner);
    me.inner.abi_version = TPP_LINK_ABI_VERSION;
    me.inner.user = &me;
    me.inner.send = &Rig::Deliver;
    me.inner.receive = &Rig::NoReceive;
    me.inner.mtu = unit_;
    me.inner.flags =
        TPP_LINK_T_BOUNDARIES;  // an unordered datagram link: boundaries only, so the CRC
                                // trailer and progress ACKs are on
    tpp_host_bad_config bc = {};
    bc.inner = me.inner;
    bc.direction = TPP_HOST_BAD_SEND;
    bc.seed = tpp_soak::Mix(o_.seed * 2U + static_cast<std::uint64_t>(s) +
                            1U);  // the seeds of the soak's bad links
    bc.rates = p.rates;
    bc.delay_min_ms = p.delay_min_ms;
    bc.delay_max_ms = p.delay_max_ms;
    bc.reorder_hold_ms = p.hold_ms;
    bc.slots = me.slots.data();
    bc.slot_count = kBadSlots;
    bc.data = me.data.data();
    bc.data_len = static_cast<std::uint32_t>(me.data.size());
    bc.unit_max = unit_;
    if (tpp_host_bad_init(&me.bad, &bc) != TPP_LINK_OK ||
        tpp_host_bad_ops(&me.bad, &me.ops) != TPP_LINK_OK) {
      ledger.Fail("the bad link did not initialise");
      dead_ = true;
      return false;
    }
  }
  for (int s = 0; s < 2; ++s) {
    Reply r;
    const std::string init =
        std::string("init ") + (s == 0 ? "A " : "B ") + std::to_string(unit_) + " 1 " +
        std::to_string(tpp_soak::kChannels + 1U) + " " +
        std::to_string(tpp_soak::kMaxMessage) + " 2 3 4 " +
        std::to_string(tpp_soak::kNames) + " " + std::to_string(o_.seed);
    if (!Cmd(s, init, &r)) {
      return false;
    }
    if (r.rc != TPP_LINK_OK) {
      ledger.Fail("peer %c refused init with %d", s == 0 ? 'A' : 'B', r.rc);
      dead_ = true;
      return false;
    }
  }
  for (int s = 0; s < 2; ++s) {
    Reply r;
    if (!Cmd(s, "up " + std::to_string(now_), &r)) {
      return false;
    }
  }
  return true;
}

/// Adds the retransmits, refused_busy and drop_no_slot counters of peer s to its side.
void Rig::Collect(int s) {
  Reply r;
  if (!Cmd(s, "counters", &r) || r.answer.size() != 11U || r.answer[0] != "counters") {
    return;
  }
  std::uint64_t v[3] = {};
  (void)ParseU64(r.answer[3], &v[0]);   // retransmits
  (void)ParseU64(r.answer[9], &v[1]);   // refused_busy
  (void)ParseU64(r.answer[10], &v[2]);  // drop_no_slot
  side_[s].retransmits += static_cast<std::uint32_t>(v[0]);
  side_[s].busy += static_cast<std::uint32_t>(v[1]);
  side_[s].no_slot += static_cast<std::uint32_t>(v[2]);
}

/// Restarts each peer whose restart is due at now, keeping its counters and dropping the
/// units it owed or held.
void Rig::Reboots(std::uint64_t now) {
  now_ = now;
  while (next_restart_ < restarts_.size() && restarts_[next_restart_].t <= now &&
         !dead_) {
    const int s = restarts_[next_restart_++].side;
    Side& me = side_[s];
    Collect(s);  // the new link object starts its counters again
    Reply r;
    (void)Cmd(s, "restart " + std::to_string(now), &r);
    me.owed.clear();
    me.held.clear();  // a unit taken from the old link is lost with it
    ++me.epoch;
  }
}

/// Adds the counters, sessions and losses of both sides to rep and stops the peers.
void Rig::Finish(tpp_soak::Report* rep) {
  for (int s = 0; s < 2; ++s) {
    if (!dead_) {
      Collect(s);
    }
    rep->retransmits += side_[s].retransmits;
    rep->busy += side_[s].busy;
    rep->no_slot += side_[s].no_slot;
    rep->opened += sink.opened[s];
    for (unsigned i = 1; i < 6U; ++i) {
      rep->lost[i] += sink.lost[s][i];
    }
    side_[s].peer.Stop(now_);
  }
}

}  // namespace tpp_interop
