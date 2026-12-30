// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/run.h What a run of the orchestrator is given, and the
 * two ways to run a seed (lockstep, and real time over UDP); see docs/interop.md.
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_RUN_H_
#define TPP_HOST_INTEROP_RUN_H_

#include <cstdint>
#include <cstdio>
#include <string>

#include "link/tests/soak/profile.h"
#include "link/tests/soak/report.h"

namespace tpp_interop {

/// The virtual time at which every run starts (as in the soak: not 0).
constexpr std::uint64_t kStart = 1000;

/// What to run: one seed.
struct RunOptions {
  /// The command lines of peer A and peer B.
  std::string cmd[2];
  /// The seed of the traffic, the bad links, the nonces and the restarts.
  std::uint64_t seed = 1;
  /// The bad-link profile.
  const tpp_soak::Profile* profile = nullptr;
  /// Messages of the schedule (at most 65000), and the number to start before stopping
  /// (--until; 0 = all of them).
  std::uint32_t messages = 2000, until = 0;
  /// Unit size, CRC trailer included (>= 24); 0 = 24, 40, 64 or 128 by seed modulo 4.
  std::uint32_t mtu = 0;
  /// True: restarts of either peer drawn from the seed.
  bool restarts = false;
  /// The replay record (every line sent and received, with the virtual time in lockstep
  /// and the wall time in real time), or null.
  std::FILE* trace = nullptr;
  /// Real time only: messages per second (the schedule is stretched or squeezed to that
  /// rate), the wall-clock bound in ms within which every command must have got its
  /// ending line (0 = 120 s), and the most commands per peer and channel that wait for an
  /// ending line (the window).
  std::uint32_t rate = 500, bound_ms = 0, window = 8;
  /// Streaming runs (docs/interop.md section 8): the stream window word of peer A and of
  /// peer B, the items to carry in each direction (a run ends when both directions
  /// carried at least that many), and the name of the scripted scenario ("all", or empty
  /// for the long run).
  std::uint32_t stream_window[2] = {4, 4}, items = 10000;
  /// The mean number of items in each stream of one call (a call has 0.7 to 1.3 times as
  /// many; a harsh link ends a long call with UNAVAILABLE).
  std::uint32_t call_items = 1000;
  /// The scenario to run (--scenario).
  std::string scenario;
  /// Real time over CAN frames (--can [--fd]): the peers get "--can-udp LOCAL PEER
  /// [--fd]" and FLAGS 5 in the init line, the unit is 244 unless --mtu says another,
  /// there is no bad link.
  bool can = false, fd = false;
};

/// The profile of a real-time run without a bad link (a plain loopback socket):
/// "--profile none".
inline const tpp_soak::Profile* NoProfile() {
  static const tpp_soak::Profile kNone = {"none", {0, 0, 0, 0, 0}, 1, 1, 1};
  return &kNone;
}

/// The unit size of a run: mtu, or the soak's choice by seed (over CAN frames the default
/// of the binding, 244).
inline std::uint32_t UnitSize(const RunOptions& o) {
  static const std::uint32_t kMtus[4] = {24, 40, 64, 128};
  return o.mtu != 0U ? o.mtu : (o.can ? 244U : kMtus[o.seed % 4U]);
}

/// A free UDP port on 127.0.0.1 (bind an ephemeral one and let go of it); 0 when there is
/// none.
std::uint32_t FreeUdpPort();

/// The init line of a real-time peer: role (0 = A), unit size, transport FLAGS (1 over
/// UDP, 5 over CAN frames), max_message and the seed.
std::string RtInitLine(int role, std::uint32_t unit, std::uint32_t flags,
                       std::uint32_t max_message, std::uint64_t seed);

/// Runs the scripted real-time run over CAN frames (--can-script): a session, publishes,
/// calls and a ping, and messages of 4,500 bytes in both directions, with the checks of
/// what arrived; 0 when every check held (it prints a line for each).
int RunCanScript(const RunOptions& o);

/// Runs one seed in lockstep virtual time against two peer processes and checks it with
/// the soak ledger.
tpp_soak::Report RunLockstep(const RunOptions& o);

/// Runs one seed over real UDP on localhost in real time (the peers run their own clocks
/// and sockets, this program the traffic) and checks it with the same ledger.
tpp_soak::Report RunUdp(const RunOptions& o);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RUN_H_
