// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/runs/rt_run.h The real-time run: two peer processes over real
 * UDP, a wall clock, and the traffic and the checks owned here (docs/interop.md section
 * 6). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_RT_RUN_H_
#define TPP_HOST_INTEROP_RT_RUN_H_

#include <chrono>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "link/tests/interop/peer/feed.h"
#include "link/tests/interop/rig/proc.h"
#include "link/tests/interop/rig/run.h"
#include "link/tests/interop/rig/sink.h"
#include "link/tests/soak/ledger.h"

namespace tpp_interop {

/// A command that waits for its ending line.
struct Open {
  /// Milliseconds since the start of the run when it was written.
  std::uint64_t at;
  /// 'a' acknowledged publish, 'b' best effort, 'c' call.
  char kind;
  /// The channel.
  std::uint32_t chan;
};

/// One peer of a real-time run.
struct RtSide {
  /// The process (the current incarnation).
  Proc proc;
  /// True while its output is open; after its banner; while it is killed and not yet
  /// started again.
  bool live = false, banner = false, down = false;
  /// The commands without an ending line, by tag.
  std::map<std::uint32_t, Open> open;
  /// Starts of its process so far, minus one.
  std::uint32_t incarnation = 0;
};

/// One seed in real time.
class RtRun {
 public:
  /// Prepares the run of o (the schedule is stretched to o.rate).
  explicit RtRun(const RunOptions& o);
  /// Runs it and returns the row of the table.
  tpp_soak::Report Run();

 private:
  /// Milliseconds since the start of the run.
  std::uint64_t Ms() const;
  /// Writes a line to the trace file: time, peer, direction (> sent, < received), text.
  void Trace(int s, char dir, const std::string& text) const;
  /// Starts (or starts again) the process of side s and sends it init; false when the
  /// program does not start.
  bool Launch(int s);
  /// Kills side s, reads what it had printed, and ends what it had open with UNAVAILABLE;
  /// it stays down.
  void Kill(int s);
  /// Waits up to wait_ms for output of either peer and handles every line that arrived.
  void Pump(int wait_ms);
  /// Reads what side s printed (until nothing is waiting) and handles its lines.
  void Read(int s);
  /// Handles one line of side s: the check of its grammar, the ledger, and the reply to a
  /// request.
  void Handle(int s, const std::string& line);
  /// The ending line of the command with this tag of side s (done, result, sent or
  /// refused); false when there is none to end.
  bool End(int s, std::uint32_t tag, const char* what);
  /// Writes the reply to a served request to side s.
  void Answer(int s, const Served& sv);
  /// Starts the item on its side; OK, or WOULD_BLOCK while the side is down.
  std::int32_t Issue(const tpp_soak::Item& it);
  /// Fails the run when a peer ended by itself, or a command waits longer than the bound.
  void Watch();
  /// True when no command of either side waits for its ending line.
  bool Quiet() const;
  /// Adds the counters line of a peer to the report.
  void AddCounters(const std::vector<std::string>& w);

  /// The options, the ledger and what feeds it.
  RunOptions o_;
  /// The ledger of the run.
  tpp_soak::Ledger ledger_;
  /// The event lines as ledger entries.
  Sink sink_;
  /// The traffic.
  Feed feed_;
  /// The start of the run.
  std::chrono::steady_clock::time_point t0_;
  /// The two peers, and their ports.
  RtSide side_[2];
  /// The UDP ports of A and B.
  std::uint32_t port_[2] = {};
  /// The report being filled in.
  tpp_soak::Report rep_;
  /// Items taken so far, and the wall-clock bound of an ending line.
  std::uint32_t started_ = 0, bound_ms_ = 0;
  /// True after quit was written.
  bool quit_ = false;
  /// The requests served so far, by side, session and call id (a call id is served once
  /// per session).
  std::set<std::tuple<int, std::uint32_t, std::uint32_t>> served_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RT_RUN_H_
