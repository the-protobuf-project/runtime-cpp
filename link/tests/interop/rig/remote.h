// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/remote.h A peer process as the orchestrator sees it: one
 * command line out, the lines of its answer in (docs/interop.md section 3).
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_REMOTE_H_
#define TPP_HOST_INTEROP_REMOTE_H_

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "link/tests/interop/rig/proc.h"

namespace tpp_interop {

/// The answer to one command.
struct Reply {
  /// The event lines in the order the peer saw them, each split into words (message,
  /// request, done, result, event).
  std::vector<std::vector<std::string>> events;
  /// The words of the answer line (unit, none, deadline, counters), empty when the
  /// command has none.
  std::vector<std::string> answer;
  /// The local result code of the command.
  std::int32_t rc = 0;
};

/// A running peer.
class RemotePeer {
 public:
  /// Starts cmdline (the peer reads commands on stdin) and reads its banner; name (A or
  /// B) labels the trace; trace may be null. False with error().
  bool Start(const std::string& cmdline, char name, std::FILE* trace);
  /// Sends line as the command of virtual time t, reads the answer up to "ok"; false when
  /// the peer answered "err", died or broke the grammar.
  bool Do(std::uint64_t t, const std::string& line, Reply* r);
  /// Sends quit at virtual time t and waits for the peer to exit.
  void Stop(std::uint64_t t);
  /// What went wrong last.
  const std::string& error() const {
    return error_;
  }

 private:
  /// Writes one trace line: time, peer, direction (> sent, < received) and the text.
  void Trace(std::uint64_t t, char dir, const std::string& text) const;

  /// The process.
  Proc proc_;
  /// The trace file, or null.
  std::FILE* trace_ = nullptr;
  /// The peer's letter.
  char name_ = '?';
  /// The last error.
  std::string error_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_REMOTE_H_
