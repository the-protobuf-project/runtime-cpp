// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/proc.h A child process with a pipe to its stdin and one
 * from its stdout (posix_spawn); the orchestrator drives peers through it.
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PROC_H_
#define TPP_HOST_INTEROP_PROC_H_

#include <string>
#include <sys/types.h>
#include <vector>

namespace tpp_interop {

/// Splits a command line at white space (no quoting); the first word is the program,
/// looked up in PATH when it has no slash.
std::vector<std::string> SplitCommand(const std::string& cmd);

/// One child process.
class Proc {
 public:
  /// Kills the child if it still runs.
  ~Proc() {
    Kill();
  }
  /// Not copyable.
  Proc() = default;
  /// Not copyable.
  Proc(const Proc&) = delete;
  /// Not assignable.
  Proc& operator=(const Proc&) = delete;
  /// Starts argv with its stdin and stdout on pipes (its stderr is ours); false when the
  /// program cannot start.
  bool Spawn(const std::vector<std::string>& argv);
  /// Writes line and an LF to the child; false when the pipe is broken.
  bool WriteLine(const std::string& line);
  /// Waits for one whole line (LF removed); false at the end of the child's output, or
  /// when nothing arrived for timeout_ms (then timed_out() is true).
  bool ReadLine(std::string* line, int timeout_ms);
  /// True when the last ReadLine gave up waiting.
  bool timed_out() const {
    return timed_out_;
  }
  /// Reads what is available now into the buffer (call when poll says the pipe is
  /// readable); false at the end of the output.
  bool Fill();
  /// Takes one complete line out of the buffer; false when there is none yet.
  bool PopLine(std::string* line);
  /// The descriptor of the child's output, for poll; -1 when closed.
  int fd() const {
    return from_;
  }
  /// Closes the child's stdin (it sees the end of its input).
  void CloseStdin();
  /// Sends SIGKILL and reaps the child but keeps its output open, so that what it already
  /// printed can still be read.
  void Terminate();
  /// Sends SIGKILL, reaps the child and closes both pipes; safe to call twice.
  void Kill();
  /// Waits for the child to exit by itself; returns its exit code (-1 for a signal or
  /// when there is none).
  int Wait();

 private:
  /// The child, 0 when none.
  pid_t pid_ = 0;
  /// Our end of the child's stdin, and of its stdout; -1 when closed.
  int to_ = -1, from_ = -1;
  /// True when the last ReadLine timed out.
  bool timed_out_ = false;
  /// Bytes read and not yet returned as lines.
  std::string buf_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PROC_H_
