// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/sink.h Feeds the event lines of the peers into the soak
 * ledger (link/tests/soak/ledger.h): the same checks for the lockstep run and the UDP
 * run. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_SINK_H_
#define TPP_HOST_INTEROP_SINK_H_

#include <cstdint>
#include <string>
#include <vector>

#include "link/tests/soak/ledger.h"

namespace tpp_interop {

/// The tag of a message: its stream in the high bits, its counter in the low 16 bits (so
/// a result line names the ledger entry by itself).
inline std::uint32_t MakeTag(std::uint32_t key, std::uint32_t counter) {
  return (key << 16U) | counter;
}

/// A request the ledger could name, to be answered by the caller.
struct Served {
  /// True when the request was delivered and named.
  bool valid = false;
  /// The call id, the stream of the request and its counter.
  std::uint32_t call = 0, key = 0, counter = 0;
};

/// The ledger's view of the event lines of side 0 (A) and side 1 (B).
class Sink {
 public:
  /// Checks into ledger.
  explicit Sink(tpp_soak::Ledger& ledger) : ledger_(ledger) {}
  /// Handles one event line (message, request, done, result or event) of a side; a
  /// request that was delivered is returned in served. A line that does not fit the
  /// grammar fails the ledger.
  void OnEvent(int side, const std::vector<std::string>& w, Served* served);
  /// Begins numbering the sessions of a side at base (a restarted peer process starts
  /// again at zero).
  void Rebase(int side, std::uint32_t base) {
    session_[side] = base;
  }
  /// The receiver session of a side: it grows at every OPEN event.
  std::uint32_t session(int side) const {
    return session_[side];
  }
  /// Sessions lost by cause (index TPP_LINK_LOST_*) and sessions opened, by side.
  std::uint32_t lost[2][6] = {}, opened[2] = {};

 private:
  /// Ends the message with this tag (a bad tag fails the ledger).
  void Result(const std::vector<std::string>& w, bool with_payload);
  /// The ledger.
  tpp_soak::Ledger& ledger_;
  /// The session counters.
  std::uint32_t session_[2] = {};
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_SINK_H_
