// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/sim.cc One soak run; see sim.h. @ingroup link_tests */
#include "link/tests/soak/sim.h"

#include <chrono>
#include <vector>

#include "link/drivers/memory/pair.h"
#include "link/tests/soak/node.h"
#include "link/tests/soak/traffic.h"

namespace tpp_soak {
namespace {
/// The virtual clock at the start (not 0, so that a deadline of 0 is never meaningful).
constexpr std::uint64_t kStart = 1000;
/// Units each queue of the pair holds.
constexpr std::uint32_t kQueue = 512;
/// Largest number of rounds at one instant before the run is called a livelock.
constexpr int kMaxRounds = 200000;

/// The two nodes, the traffic and the clock of one run.
struct Rig {
  /// Builds both nodes over the ends given in ns and the schedule of the seed.
  Rig(const Options& o, const NodeSetup* ns)
      : ledger(o.seed),
        a(ns[0], ledger),
        b(ns[1], ledger),
        traffic(MakeSchedule(o.seed, o.messages, kStart, o.calls)) {}
  /// Runs rounds at the instant now until nothing moves any more; false on a livelock.
  bool Settle(std::uint64_t now) {
    Node* both[2] = {&a, &b};
    for (int round = 0; round < kMaxRounds; ++round) {
      const std::uint64_t before = a.Activity() + b.Activity() + started;
      started += traffic.Pump(both, ledger, now);
      a.Step(now);
      b.Step(now);
      if (a.Activity() + b.Activity() + started == before) {
        return true;
      }
    }
    return false;
  }
  /// The earliest time that needs a step after now, or UINT64_MAX; never now or earlier.
  std::uint64_t Next(std::uint64_t now) const {
    std::uint64_t n =
        a.NextDeadline() < b.NextDeadline() ? a.NextDeadline() : b.NextDeadline();
    n = n < traffic.NextTime() ? n : traffic.NextTime();
    return n <= now ? now + 1 : n;
  }
  /// The ledger.
  Ledger ledger;
  /// Node A (sends on direction 0) and node B.
  Node a, b;
  /// The traffic.
  Traffic traffic;
  /// Items accepted so far.
  std::uint32_t started = 0;
};
}  // namespace

/// Runs one seed to the end (every message resolved, or the virtual-time bound) and
/// checks it.
Report RunSeed(const Options& o) {
  const auto t0 = std::chrono::steady_clock::now();
  Report rep;
  rep.seed = o.seed;
  rep.profile = o.profile->name;
  static const std::uint32_t kMtus[4] = {24, 40, 64, 128};
  rep.mtu = o.mtu != 0U ? o.mtu : kMtus[o.seed % 4U];
  rep.scheduled = o.messages;
  std::vector<std::uint8_t> ab(
      static_cast<std::size_t>(TPP_HOST_QUEUE_MEM(kQueue, rep.mtu))),
      ba(ab.size());
  tpp_host_pair pair = {};
  tpp_host_pair_config pc = {};
  pc.mtu = rep.mtu;
  pc.flags = TPP_LINK_T_BOUNDARIES;  // an unordered datagram link: boundaries only, so
                                     // the CRC trailer and progress ACKs are on
  pc.mem_ab = ab.data();
  pc.mem_ab_len = static_cast<std::uint32_t>(ab.size());
  pc.mem_ba = ba.data();
  pc.mem_ba_len = static_cast<std::uint32_t>(ba.size());
  NodeSetup ns[2];
  bool built = tpp_host_pair_init(&pair, &pc) == TPP_LINK_OK;
  for (std::uint32_t i = 0; i < 2U; ++i) {
    ns[i].index = i;
    ns[i].seed = o.seed;
    ns[i].profile = o.profile;
    built = built && tpp_host_pair_ops(&pair, i, &ns[i].inner) == TPP_LINK_OK;
  }
  Rig rig(o, ns);
  if (!built || !rig.a.ok() || !rig.b.ok()) {
    rep.ok = false;
    rep.fail = "setup failed (pair, link or pump did not initialise)";
    return rep;
  }
  const std::uint64_t bound =
      kStart + (rig.traffic.EndTime() - kStart) + 600000ULL + 2000ULL * o.messages;
  std::uint64_t now = kStart;
  rig.a.Start(now);
  rig.b.Start(now);
  for (;;) {
    rig.ledger.now_ms = now;
    if (!rig.Settle(now)) {
      rig.ledger.Fail("livelock: the instant did not settle after %d rounds", kMaxRounds);
      break;
    }
    if (rig.traffic.Done() && rig.ledger.pending() == 0U) {
      break;
    }
    const std::uint64_t next = rig.Next(now);
    if (next == UINT64_MAX) {
      rig.ledger.Fail(
          "stuck: no timer anywhere, %u messages or calls without result, %zu replies "
          "wait; link states A %u B %u;%s",
          rig.ledger.pending(), rig.a.PendingReplies() + rig.b.PendingReplies(),
          tpp_link_get_state(rig.a.link()), tpp_link_get_state(rig.b.link()),
          rig.traffic.Describe().c_str());
      break;
    }
    if (next > bound) {
      rig.ledger.Fail(
          "hang: virtual-time bound of %llu ms passed with %u messages or calls "
          "unresolved",
          static_cast<unsigned long long>(bound - kStart), rig.ledger.pending());
      break;
    }
    now = next;
  }
  // Let units still held by the bad links reach their end, so that best-effort deliveries
  // are counted.
  for (const std::uint64_t limit = now + 20000ULL;
       rig.a.Stored() + rig.b.Stored() > 0U && now < limit && !rig.ledger.failed();) {
    now = rig.Next(now);
    rig.ledger.now_ms = now;
    if (!rig.Settle(now)) {
      break;
    }
  }
  rig.ledger.Audit();
  rep.vtime_ms = now - kStart;
  rep.started = rig.started;
  rep.skipped_calls = rig.traffic.skipped_calls;
  rep.t = rig.ledger.Count();
  Node* nodes[2] = {&rig.a, &rig.b};
  for (const Node* n : nodes) {
    const tpp_link_counters c = n->Counters();
    rep.retransmits += c.retransmits;
    rep.busy += c.refused_busy;
    rep.no_slot += c.drop_no_slot;
    rep.opened += n->opened;
    rep.step_errors += n->step_errors;
    for (unsigned i = 1; i < 6U; ++i) {
      rep.lost[i] += n->lost[i];
    }
  }
  rep.ok = !rig.ledger.failed();
  rep.fail = rig.ledger.first_fail();
  rep.wall_ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
          .count();
  return rep;
}

}  // namespace tpp_soak
