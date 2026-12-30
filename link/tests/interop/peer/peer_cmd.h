// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_cmd.h The command interpreter of a peer: one line
 * of "linkpeer 1" in, the lines of the answer out (docs/interop.md section 3).
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PEER_CMD_H_
#define TPP_HOST_INTEROP_PEER_CMD_H_

#include <string>

#include "link/tests/interop/peer/peer_link.h"

namespace tpp_interop {

/// A peer: one link, and the answers to the commands given to it.
class Peer {
 public:
  /// A peer that injects fault into its answers (kNone for a faithful one).
  explicit Peer(Fault fault);
  /// Executes one command line and returns the whole answer: event lines, at most one
  /// answer line, "rc N" and "ok", each ending with an LF. A malformed command changes
  /// nothing and is answered by the single line "err REASON".
  std::string Handle(const std::string& line);
  /// Makes every link of this peer a required side with the key of s (before init;
  /// docs/interop.md section 9).
  void SetSecurity(const PeerSecurity& s) {
    link_.security = s;
  }
  /// True after the quit command.
  bool quit() const {
    return quit_;
  }

 private:
  /// Runs a well-formed command (numbers in n, bytes in b) and appends its answer line;
  /// returns the C result.
  std::int32_t Run(const std::string& name, const std::vector<std::uint64_t>& n,
                   const std::vector<std::uint8_t>& b);
  /// Receives the event lines of the link.
  static void Collect(void* ctx, const std::string& line);

  /// The link.
  PeerLink link_;
  /// The answer being built.
  std::string out_;
  /// True after quit.
  bool quit_ = false;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_CMD_H_
