// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/runs/run_lockstep.cc One seed in lockstep virtual time
 * against two peer processes; see run.h and docs/interop.md section 4.
 * @ingroup link_tests */
#include <chrono>

#include "link/tests/interop/rig/rig.h"
#include "link/tests/soak/traffic.h"

namespace tpp_interop {

/// Runs one seed of o in lockstep virtual time until every message and call has its
/// ending, or a failure. @return the report of the run
tpp_soak::Report RunLockstep(const RunOptions& o) {
  const auto t0 = std::chrono::steady_clock::now();
  tpp_soak::Report rep;
  rep.seed = o.seed;
  rep.profile = o.profile->name;
  rep.mtu = UnitSize(o);
  std::vector<tpp_soak::Item> items =
      tpp_soak::MakeSchedule(o.seed, o.messages, kStart, true);
  if (o.until != 0U && o.until < items.size()) {
    items.resize(o.until);
  }
  rep.scheduled = static_cast<std::uint32_t>(items.size());
  Rig rig(o, items);
  std::uint64_t now = kStart;
  if (rig.Setup()) {
    const std::uint64_t bound =
        kStart + (rig.feed.EndTime() - kStart) + 600000ULL + 2000ULL * items.size();
    for (;;) {
      rig.ledger.now_ms = now;
      rig.Reboots(now);
      if (!rig.Settle(now)) {
        rig.ledger.Fail("livelock: the instant did not settle after 200000 rounds");
        break;
      }
      if (rig.dead()) {
        break;
      }
      if (!rig.feed.error.empty()) {
        rig.ledger.Fail("%s", rig.feed.error.c_str());
        break;
      }
      if (rig.feed.Done() && rig.ledger.pending() == 0U) {
        break;
      }
      const std::uint64_t next = rig.Next(now);
      if (next == UINT64_MAX) {
        rig.ledger.Fail(
            "stuck: no timer anywhere, %u messages or calls without result, %zu replies "
            "wait;%s",
            rig.ledger.pending(), rig.OwedReplies(), rig.feed.Describe().c_str());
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
    // Let units still held by the bad links reach their end, so that best-effort
    // deliveries are counted.
    for (const std::uint64_t limit = now + 20000ULL;
         rig.Stored() > 0U && now < limit && !rig.ledger.failed();) {
      now = rig.Next(now);
      rig.ledger.now_ms = now;
      if (!rig.Settle(now)) {
        break;
      }
    }
    rig.ledger.Audit();
  }
  rep.vtime_ms = now - kStart;
  rep.started = rig.started;
  rep.skipped_calls = rig.feed.skipped_calls;
  rep.t = rig.ledger.Count();
  rig.Finish(&rep);
  rep.ok = !rig.ledger.failed();
  rep.fail = rig.ledger.first_fail();
  rep.wall_ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
          .count();
  return rep;
}

}  // namespace tpp_interop
