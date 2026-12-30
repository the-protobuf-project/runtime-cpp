// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/proc.cc The child process of the orchestrator; see
 * proc.h. @ingroup link_tests */
#include "link/tests/interop/rig/proc.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>

extern char** environ;

namespace tpp_interop {

/// Splits cmd into words at spaces and tabs (no quoting).
std::vector<std::string> SplitCommand(const std::string& cmd) {
  std::vector<std::string> w;
  std::string cur;
  for (const char c : cmd) {
    if (c == ' ' || c == '\t') {
      if (!cur.empty()) {
        w.push_back(cur);
      }
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) {
    w.push_back(cur);
  }
  return w;
}

namespace {
/// Makes fd close on exec, so that a second child does not inherit the pipes of the
/// first.
void CloseOnExec(int fd) {
  (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
}
}  // namespace

/// Starts argv as a child with pipes to its stdin and from its stdout. @return false when
/// the pipes or the start fail
bool Proc::Spawn(const std::vector<std::string>& argv) {
  if (argv.empty()) {
    return false;
  }
  int in[2], out[2];
  if (pipe(in) != 0) {
    return false;
  }
  if (pipe(out) != 0) {
    close(in[0]);
    close(in[1]);
    return false;
  }
  for (const int fd : {in[0], in[1], out[0], out[1]}) {
    CloseOnExec(fd);
  }
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_adddup2(&fa, in[0], 0);
  posix_spawn_file_actions_adddup2(&fa, out[1], 1);
  std::vector<char*> args;
  args.reserve(argv.size());
  for (const std::string& a : argv) {
    args.push_back(const_cast<char*>(a.c_str()));
  }
  args.push_back(nullptr);
  const int rc = posix_spawnp(&pid_, args[0], &fa, nullptr, args.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  close(in[0]);
  close(out[1]);
  if (rc != 0) {
    pid_ = 0;
    close(in[1]);
    close(out[0]);
    return false;
  }
  to_ = in[1];
  from_ = out[0];
  buf_.clear();
  return true;
}

/// Writes line and a newline to the child, all of it. @return false when the pipe is
/// closed
bool Proc::WriteLine(const std::string& line) {
  const std::string s = line + "\n";
  std::size_t off = 0;
  while (off < s.size()) {
    const ssize_t n = write(to_, s.data() + off, s.size() - off);
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return false;
    }
    off += static_cast<std::size_t>(n);
  }
  return true;
}

/// Reads what the child wrote into the buffer. @return false at the end of its output or
/// on an error
bool Proc::Fill() {
  char b[4096];
  for (;;) {
    const ssize_t n = read(from_, b, sizeof b);
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return false;
    }
    buf_.append(b, static_cast<std::size_t>(n));
    return true;
  }
}

/// Takes the first whole line out of the buffer into line. @return false when the buffer
/// has none
bool Proc::PopLine(std::string* line) {
  const std::size_t at = buf_.find('\n');
  if (at == std::string::npos) {
    return false;
  }
  *line = buf_.substr(0, at);
  buf_.erase(0, at + 1U);
  return true;
}

/// Reads one line of the child into line, waiting at most timeout_ms for each read.
/// @return false on a timeout (timed_out() is then true) or at the end of its output
bool Proc::ReadLine(std::string* line, int timeout_ms) {
  timed_out_ = false;
  while (!PopLine(line)) {
    pollfd p = {from_, POLLIN, 0};
    if (poll(&p, 1, timeout_ms) == 0) {
      timed_out_ = true;
      return false;
    }
    if (!Fill()) {
      return false;
    }
  }
  return true;
}

/// Closes the stdin of the child.
void Proc::CloseStdin() {
  if (to_ >= 0) {
    close(to_);
  }
  to_ = -1;
}

/// Kills the child and waits for it, then closes its stdin.
void Proc::Terminate() {
  if (pid_ != 0) {
    kill(pid_, SIGKILL);
    int st = 0;
    while (waitpid(pid_, &st, 0) < 0 && errno == EINTR) {}
    pid_ = 0;
  }
  CloseStdin();
}

/// Kills the child and closes both pipes.
void Proc::Kill() {
  Terminate();
  if (from_ >= 0) {
    close(from_);
  }
  from_ = -1;
}

/// Waits for the child to end and closes its pipes. @return its exit code, -1 when it did
/// not exit by itself
int Proc::Wait() {
  int code = -1;
  if (pid_ != 0) {
    int st = 0;
    while (waitpid(pid_, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) {
      code = WEXITSTATUS(st);
    }
    pid_ = 0;
  }
  Kill();
  return code;
}

}  // namespace tpp_interop
