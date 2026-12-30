// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/remote.cc A peer process as the orchestrator sees it; see
 * remote.h. @ingroup link_tests */
#include "link/tests/interop/rig/remote.h"

#include <cinttypes>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace {
/// How long a peer may take to answer one command (a hung peer is a failure, not a hang
/// of the test).
constexpr int kAnswerTimeoutMs = 30000;
}  // namespace

/// Writes one line of the trace: the time t, the peer, the direction dir (> or <) and
/// text.
void RemotePeer::Trace(std::uint64_t t, char dir, const std::string& text) const {
  if (trace_ != nullptr) {
    std::fprintf(trace_, "%" PRIu64 " %c %c %s\n", t, name_, dir, text.c_str());
  }
}

/// Starts the peer cmdline as name and reads its banner. @return false, with the reason
/// in error(), when it does not start or does not greet
bool RemotePeer::Start(const std::string& cmdline, char name, std::FILE* trace) {
  name_ = name;
  trace_ = trace;
  if (!proc_.Spawn(SplitCommand(cmdline))) {
    error_ = "cannot start '" + cmdline + "'";
    return false;
  }
  std::string line;
  if (!proc_.ReadLine(&line, kAnswerTimeoutMs) || line != kBanner) {
    error_ = "'" + cmdline + "' did not start with the line '" + kBanner + "' (got '" +
             line + "')";
    return false;
  }
  Trace(0, '<', line);
  return true;
}

/// Sends line to the peer at time t and reads its answer into r. @return false, with the
/// reason in error(), when the peer refuses, hangs, ends or answers outside the grammar
bool RemotePeer::Do(std::uint64_t t, const std::string& line, Reply* r) {
  *r = Reply();
  Trace(t, '>', line);
  if (!proc_.WriteLine(line)) {
    error_ = "peer " + std::string(1, name_) + " does not read commands any more";
    return false;
  }
  for (std::string in;;) {
    if (!proc_.ReadLine(&in, kAnswerTimeoutMs)) {
      error_ = "peer " + std::string(1, name_) +
               (proc_.timed_out() ? " did not answer within 30 s: '"
                                  : " ended its output while answering '") +
               line + "'";
      return false;
    }
    Trace(t, '<', in);
    const std::vector<std::string> w = Split(in);
    if (w.empty()) {
      continue;
    }
    if (w[0] == "ok") {
      return true;
    }
    if (w[0] == "err") {
      error_ = "peer ";
      error_.append(1, name_).append(" refused '").append(line).append("': ").append(in);
      return false;
    }
    if (w[0] == "rc" && w.size() == 2U && ParseI32(w[1], &r->rc)) {
      continue;
    }
    if (w[0] == "unit" || w[0] == "none" || w[0] == "deadline" || w[0] == "counters") {
      r->answer = w;
    } else if (w[0] == "message" || w[0] == "request" || w[0] == "done" ||
               w[0] == "result" || w[0] == "event" || w[0] == "item" || w[0] == "ritem") {
      r->events.push_back(w);
    } else {
      error_ =
          "peer " + std::string(1, name_) + " sent a line outside the grammar: " + in;
      return false;
    }
  }
}

/// Sends quit at time t, waits for the peer and kills it.
void RemotePeer::Stop(std::uint64_t t) {
  Reply r;
  if (Do(t, "quit", &r)) {
    (void)proc_.Wait();
  }
  proc_.Kill();
}

}  // namespace tpp_interop
