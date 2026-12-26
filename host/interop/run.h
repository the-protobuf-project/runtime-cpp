// What a run of the orchestrator is given, and the two ways to run a seed (lockstep and UDP); see docs/interop.md.
#ifndef TPP_HOST_INTEROP_RUN_H_
#define TPP_HOST_INTEROP_RUN_H_

#include <cstdint>
#include <cstdio>
#include <string>

#include "host/soak/profile.h"
#include "host/soak/report.h"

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
  /// Messages of the schedule (at most 65000), and the number to start before stopping (--until; 0 = all of them).
  std::uint32_t messages = 2000, until = 0;
  /// Unit size, CRC trailer included (>= 24); 0 = 24, 40, 64 or 128 by seed modulo 4.
  std::uint32_t mtu = 0;
  /// True: restarts of either peer drawn from the seed.
  bool restarts = false;
  /// The replay record (every line sent and received, with the virtual time), or null.
  std::FILE* trace = nullptr;
};

/// The unit size of a run: mtu, or the soak's choice by seed.
inline std::uint32_t UnitSize(const RunOptions& o) {
  static const std::uint32_t kMtus[4] = {24, 40, 64, 128};
  return o.mtu != 0U ? o.mtu : kMtus[o.seed % 4U];
}

/// Runs one seed in lockstep virtual time against two peer processes and checks it with the soak ledger.
tpp_soak::Report RunLockstep(const RunOptions& o);

/// Runs one seed over real UDP on localhost in real time (the peers run the traffic themselves) and checks it with the same ledger.
tpp_soak::Report RunUdp(const RunOptions& o);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RUN_H_
