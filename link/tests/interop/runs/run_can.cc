// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/runs/run_can.cc The scripted real-time run over CAN frames
 * (--can-script): two peers, one session, and the traffic that a binding must carry:
 * publishes, a call, a ping, and messages of 4,500 bytes (19 units of 244 bytes, each
 * many frames) in both directions. A line printed for each check. Over UDP a frame can be
 * lost under load, which Link repairs, so a check waits up to kWaitMs for what it needs;
 * a best-effort message is checked only as "sent" (it may be lost for good).
 * @ingroup link_tests */
#include <poll.h>

#include <chrono>
#include <cstdio>
#include <deque>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/rig/proc.h"
#include "link/tests/interop/rig/run.h"

namespace tpp_interop {
namespace {
/// The wait for one line, in ms, and the size of the large messages.
constexpr int kWaitMs = 20000;
constexpr std::uint32_t kBig = 4500, kMaxMessage = 5000;

/// n bytes that depend on n and salt.
std::vector<std::uint8_t> Bytes(std::uint32_t n, std::uint8_t salt) {
  std::vector<std::uint8_t> v(n);
  for (std::uint32_t i = 0; i < n; ++i) {
    v[i] = static_cast<std::uint8_t>(i * 7U + (i >> 8U) + salt);
  }
  return v;
}

/// The two peers and the lines they printed that nobody has taken yet.
class Script {
 public:
  explicit Script(const RunOptions& o) : o_(o) {}
  /// Runs every step; 0 when each held.
  int Run();

 private:
  /// Starts both peers and initialises them.
  bool Start();
  /// Writes a command to side s.
  bool Send(int s, const std::string& cmd) {
    return side_[s].proc.WriteLine(cmd);
  }
  /// Waits for a line of side s that starts with prefix (taking it out), reading both
  /// sides meanwhile; false after kWaitMs, or when a peer says "err".
  bool Next(int s, const std::string& prefix, std::string* line);
  /// One step: prints its name and the result; false when it failed.
  bool Step(const char* name, bool ok);
  /// A message of n bytes by an acknowledged publish from side s on channel chan with the
  /// id: done on the sender, the same bytes on the receiver.
  bool Publish(int s, std::uint32_t chan, std::uint32_t id, std::uint32_t tag,
               const std::vector<std::uint8_t>& p);
  /// A call from side s with request and reply bytes: the request on the other side, the
  /// reply back as the result.
  bool Call(int s, std::uint32_t tag, const std::vector<std::uint8_t>& req,
            const std::vector<std::uint8_t>& rep);
  /// A PING from side s: its done line.
  bool Ping(int s, std::uint32_t tag);
  /// One peer and the lines it printed that nobody took yet.
  struct Side {
    Proc proc;
    std::deque<std::string> lines;
    bool ended = false;  ///< Its output is at the end: the process is gone.
  };
  /// The two peers.
  Side side_[2];
  /// What the run was given.
  RunOptions o_;
};

/// Prints "ok" or "FAILED" and name. @return ok
bool Script::Step(const char* name, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", name);
  std::fflush(stdout);
  return ok;
}

/// Waits for a line of side s that starts with prefix and takes it out; see the
/// declaration in the class.
bool Script::Next(int s, const std::string& prefix, std::string* line) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(kWaitMs);
  while (std::chrono::steady_clock::now() < end) {
    for (int k = 0; k < 2; ++k) {
      for (auto it = side_[k].lines.begin(); it != side_[k].lines.end(); ++it) {
        if (it->compare(0, 4, "err ") == 0) {
          return std::printf("peer %c: %s\n", k == 0 ? 'A' : 'B', it->c_str()), false;
        }
        if (k == s && it->compare(0, prefix.size(), prefix) == 0) {
          *line = *it;
          side_[k].lines.erase(it);
          return true;
        }
      }
    }
    if (side_[s].ended) {
      break;  // every line it printed was looked at
    }
    pollfd fds[2] = {{side_[0].ended ? -1 : side_[0].proc.fd(), POLLIN, 0},
                     {side_[1].ended ? -1 : side_[1].proc.fd(), POLLIN, 0}};
    if (poll(fds, 2, 50) > 0) {
      for (int k = 0; k < 2; ++k) {
        if (fds[k].revents == 0) {
          continue;
        }
        side_[k].ended = !side_[k].proc.Fill();
        for (std::string l; side_[k].proc.PopLine(&l);) {
          side_[k].lines.push_back(l);
        }
      }
    }
  }
  std::printf("no line '%s' of peer %c %s\n", prefix.c_str(), s == 0 ? 'A' : 'B',
              side_[s].ended ? "before its output ended" : "in time");
  return false;
}

/// Starts both peers on two free UDP ports, inits them and waits for both sessions to
/// open. @return false when a step fails
bool Script::Start() {
  const std::uint32_t port[2] = {FreeUdpPort(), FreeUdpPort()};
  if (port[0] == 0U || port[1] == 0U || port[0] == port[1]) {
    return std::printf("no free UDP port\n"), false;
  }
  for (int s = 0; s < 2; ++s) {
    const std::string cmd = o_.cmd[s] + " --can-udp " + std::to_string(port[s]) + " " +
                            std::to_string(port[1 - s]) + (o_.fd ? " --fd" : "");
    if (!side_[s].proc.Spawn(SplitCommand(cmd))) {
      return std::printf("cannot start '%s'\n", cmd.c_str()), false;
    }
  }
  std::string l;
  for (int s = 0; s < 2; ++s) {
    if (!Next(s, kBanner, &l)) {
      return false;
    }
    (void)Send(s, RtInitLine(s, UnitSize(o_), 5U, kMaxMessage, o_.seed));
  }
  return Next(0, "event OPEN", &l) && Next(1, "event OPEN", &l);
}

/// Publishes p acknowledged from side s and checks the done line and the bytes at the
/// other side.
bool Script::Publish(int s, std::uint32_t chan, std::uint32_t id, std::uint32_t tag,
                     const std::vector<std::uint8_t>& p) {
  std::string l;
  const std::string hex = ToHex(p.data(), p.size());
  (void)Send(s, "publish 0 " + std::to_string(chan) + " " + std::to_string(id) + " ack " +
                    std::to_string(tag) + " " + hex);
  return Next(s, "done " + std::to_string(tag) + " 0", &l) &&
         Next(1 - s, "message " + std::to_string(chan) + " " + std::to_string(id) + " 1 ",
              &l) &&
         l.substr(l.rfind(' ') + 1U) == hex;
}

/// Calls from side s with req, answers at the other side with rep, and checks the result
/// carries rep.
bool Script::Call(int s, std::uint32_t tag, const std::vector<std::uint8_t>& req,
                  const std::vector<std::uint8_t>& rep) {
  std::string l;
  (void)Send(s, "call 0 1 50 15000 " + std::to_string(tag) + " " +
                    ToHex(req.data(), req.size()));
  if (!Next(1 - s, "request ", &l)) {
    return false;
  }
  const std::vector<std::string> w = Split(l);
  if (w.size() != 6U || w[5] != ToHex(req.data(), req.size())) {
    return false;
  }
  (void)Send(1 - s, "reply 0 " + w[1] + " 0 " + ToHex(rep.data(), rep.size()));
  return Next(s, "result " + std::to_string(tag) + " 0 ", &l) &&
         l.substr(l.rfind(' ') + 1U) == ToHex(rep.data(), rep.size());
}

/// Pings from side s and waits for its done line.
bool Script::Ping(int s, std::uint32_t tag) {
  std::string l;
  (void)Send(s, "ping 0 " + std::to_string(tag));
  return Next(s, "done " + std::to_string(tag) + " 0", &l);
}

/// Runs the steps of the script in order, stops the peers and prints the verdict. @return
/// 0 when every step held, 1 otherwise
int Script::Run() {
  std::string l;
  bool ok = Step("two peers, one session over CAN frames", Start());
  ok = ok && Step("acknowledged publish A to B (10 bytes)",
                  Publish(0, 1, 40, 1001, Bytes(10, 1)));
  ok = ok && Step("acknowledged publish B to A (200 bytes)",
                  Publish(1, 2, 41, 2001, Bytes(200, 2)));
  if (ok) {
    (void)Send(0, "publish 0 3 42 be 1003 " + ToHex(Bytes(30, 3).data(), 30));
  }
  ok = ok && Step("best-effort publish A to B is sent", Next(0, "sent 1003", &l));
  ok = ok && Step("call A to B (20 bytes, reply 40 bytes)",
                  Call(0, 1004, Bytes(20, 4), Bytes(40, 5)));
  ok = ok && Step("ping A", Ping(0, 1005));
  ok = ok &&
       Step("a message of 4,500 bytes A to B", Publish(0, 1, 43, 1006, Bytes(kBig, 6)));
  ok = ok &&
       Step("a message of 4,500 bytes B to A", Publish(1, 3, 44, 2002, Bytes(kBig, 7)));
  ok = ok && Step("a call of 4,500 bytes A to B with a reply of 4,500 bytes",
                  Call(0, 1007, Bytes(kBig, 8), Bytes(kBig, 9)));
  ok = ok && Step("a call of 4,500 bytes B to A with a reply of 4,500 bytes",
                  Call(1, 2003, Bytes(kBig, 10), Bytes(kBig, 11)));
  for (int s = 0; s < 2; ++s) {
    (void)Send(s, "quit");
  }
  for (int s = 0; s < 2; ++s) {
    ok = Next(s, "bye", &l) && ok;
  }
  std::printf("%s\n", ok ? "all checks passed" : "CHECKS FAILED");
  return ok ? 0 : 1;
}
}  // namespace

/// Runs the scripted CAN run of o. @return 0 when every check held, 1 otherwise
int RunCanScript(const RunOptions& o) {
  Script s(o);
  return s.Run();
}

}  // namespace tpp_interop
