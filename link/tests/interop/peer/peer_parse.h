// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_parse.h The grammar of a command line of "linkpeer
 * 1": the names, the kinds of the arguments and the parsing (docs/interop.md sections 2
 * and 6). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PEER_PARSE_H_
#define TPP_HOST_INTEROP_PEER_PARSE_H_

#include <cstdint>
#include <string>
#include <vector>

namespace tpp_interop {

/// A command line, parsed.
struct Parsed {
  /// The words of the line (the first is the command name).
  std::vector<std::string> words;
  /// One number per argument that is not hex (a role is 0 for A and 1 for B, a kind is 1
  /// for ack and 0 for be), in order.
  std::vector<std::uint64_t> n;
  /// The bytes of the hex argument (empty when the command has none, or when it is "-").
  std::vector<std::uint8_t> b;
  /// Empty when the line is well formed; else the reason that follows "err " in the
  /// answer.
  std::string why;
};

/// Parses line as a command of the lockstep profile (realtime false: all 17 commands) or
/// of the real-time profile (realtime true: init, publish, call, cancel, reply, ping,
/// close, counters, quit). A line that is empty, names another command or does not fit
/// its arguments sets why.
Parsed ParseCommand(const std::string& line, bool realtime);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_PARSE_H_
