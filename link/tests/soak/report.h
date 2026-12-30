// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/report.h What one soak run reports, and the table that prints
 * it. @ingroup link_tests */
#ifndef TPP_HOST_SOAK_REPORT_H_
#define TPP_HOST_SOAK_REPORT_H_

#include <cstdint>
#include <cstdio>
#include <string>

#include "link/tests/soak/ledger.h"

namespace tpp_soak {

/// The result of one seed.
struct Report {
  /// The seed, the profile name and the unit size.
  std::uint64_t seed = 0;
  /// Profile name.
  const char* profile = "";
  /// Unit size of the pair (the CRC trailer included).
  std::uint32_t mtu = 0;
  /// Items scheduled, accepted by the link, and calls skipped because tpp_link_call
  /// answered UNSUPPORTED.
  std::uint32_t scheduled = 0, started = 0, skipped_calls = 0;
  /// Counts from the ledger.
  Totals t;
  /// Sessions lost by cause (index TPP_LINK_LOST_*), summed over both sides.
  std::uint32_t lost[6] = {};
  /// Sessions opened (both sides), retransmissions, BUSY answers given (refused_busy,
  /// both sides), best-effort continuation drops.
  std::uint32_t opened = 0, retransmits = 0, busy = 0, no_slot = 0;
  /// Errors of the pump step.
  std::uint32_t step_errors = 0;
  /// Virtual time the run took, and wall time, in milliseconds.
  std::uint64_t vtime_ms = 0;
  /// Wall time in milliseconds.
  double wall_ms = 0;
  /// True when every check held.
  bool ok = true;
  /// The first failure.
  std::string fail;
};

/// Prints the header of the table.
inline void PrintHeader() {
  std::printf(
      "| seed | profile | mtu | msgs | OK | UNAVAIL | EXHAUSTED | DEADLINE | other | "
      "calls ok/all | BE dlv/sent | copies | lost R/C/P/S | retx | BUSY | BE "
      "no-slot | v-time s | wall ms | result |\n");
  std::printf(
      "|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---"
      ":|---:|---|\n");
}

/// Prints one row.
inline void PrintRow(const Report& r) {
  std::printf(
      "| %llu | %s | %u | %u | %u | %u | %u | %u | %u | %u/%u | %u/%u | %u | %u/%u/%u/%u "
      "| %u | %u | %u | %.1f | %.0f | %s |\n",
      static_cast<unsigned long long>(r.seed), r.profile, r.mtu, r.started, r.t.ok,
      r.t.unavailable, r.t.exhausted, r.t.deadline, r.t.other, r.t.replies, r.t.calls,
      r.t.be_delivered, r.t.be_sent, r.t.be_copies, r.lost[1], r.lost[2], r.lost[3],
      r.lost[5], r.retransmits, r.busy, r.no_slot,
      static_cast<double>(r.vtime_ms) / 1000.0, r.wall_ms, r.ok ? "pass" : "FAIL");
}

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_REPORT_H_
