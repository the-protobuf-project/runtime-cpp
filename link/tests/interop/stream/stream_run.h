// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_run.h The long run of streaming calls: rounds
 * of three calls over the bad link until each direction carried the target number of
 * items (docs/interop.md section 8.5). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_STREAM_RUN_H_
#define TPP_HOST_INTEROP_STREAM_RUN_H_

#include <cstdint>
#include <string>

#include "link/tests/interop/rig/run.h"
#include "link/tests/interop/stream/stream_app.h"

namespace tpp_interop {

/// What one seed of the streaming run reports.
struct StreamReport {
  /// What the run counted.
  StreamTally t;
  /// Rounds started, sessions opened and lost (both sides), the unit size.
  std::uint32_t rounds = 0, opened = 0, lost = 0, mtu = 0;
  /// What the two bad links did.
  tpp_host_bad_counters bad = {};
  /// Virtual and wall time.
  std::uint64_t vtime_ms = 0;
  /// Wall time in ms.
  double wall_ms = 0;
  /// The first failure, empty when every check held.
  std::string fail;
};

/// Reads "A" or "A,B" (stream windows 0..15; one number is for both peers) into w; false
/// for anything else.
bool ParseWindows(const char* text, std::uint32_t w[2]);

/// Runs one seed of o (its profile, windows and item target) against two peer processes.
StreamReport RunStreamSeed(const RunOptions& o);

/// Runs seeds first..first+seeds-1 of base for the profile named profile ("all" for the
/// three of the soak), prints a row for each and the verdict line, and returns the exit
/// code of the program (0: all checks passed). self is argv[0], for the replay command;
/// trace is the --trace file name or null.
int RunStreamSeeds(const RunOptions& base, std::uint64_t seeds, std::uint64_t first,
                   const char* profile, const char* self, const char* trace);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_STREAM_RUN_H_
