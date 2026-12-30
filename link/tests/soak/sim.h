// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/sim.h One soak run: two links over a pair, each direction
 * through its own bad link, a virtual clock and the traffic of a seed.
 * @ingroup link_tests */
#ifndef TPP_HOST_SOAK_SIM_H_
#define TPP_HOST_SOAK_SIM_H_

#include <cstdint>

#include "link/tests/soak/profile.h"
#include "link/tests/soak/report.h"

namespace tpp_soak {

/// What to run.
struct Options {
  /// The seed of the traffic, the bad links and the nonces.
  std::uint64_t seed = 1;
  /// The bad-link profile.
  const Profile* profile = nullptr;
  /// Messages to start (at most 65000, so that a counter fits the 16 bits of id and first
  /// payload byte).
  std::uint32_t messages = 10000;
  /// Unit size of the pair, CRC trailer included (>= 24); 0 = 24, 40, 64 or 128 by seed
  /// modulo 4 (24 is the smallest packet, 20 bytes).
  std::uint32_t mtu = 0;
  /// False: every call of the schedule becomes an acknowledged publish of the same size
  /// (to tell call faults from the rest).
  bool calls = true;
};

/// Runs one seed to the end (every message resolved, or the virtual-time bound) and
/// checks it.
Report RunSeed(const Options& o);

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_SIM_H_
