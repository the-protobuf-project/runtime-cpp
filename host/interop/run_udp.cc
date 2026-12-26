// One seed over real UDP on localhost in real time: two peer processes run the traffic themselves, this program starts them, may kill
// and restart one, collects what they print and checks it with the soak ledger. See run.h and docs/interop.md section 5.
#include <poll.h>

#include <chrono>
#include <set>
#include <thread>

#include "host/interop/lp.h"
#include "host/interop/proc.h"
#include "host/interop/run.h"
#include "host/interop/udp_audit.h"
#include "host/soak/ledger.h"
#include "host/soak/rng.h"
#include "host/udp/udp.h"

namespace tpp_interop {
namespace {
using Clock = std::chrono::steady_clock;

/// A free port: bind an ephemeral one and let go of it.
std::uint32_t FreePort() {
  tpp_host_udp u;
  if (tpp_host_udp_open(&u, "127.0.0.1", 0, 0) != TPP_LINK_OK) return 0;
  const std::uint32_t p = tpp_host_udp_port(&u);
  tpp_host_udp_close(&u);
  return p;
}

/// One peer: its process, what it printed, and what a restart needs to know.
struct Side {
  /// The process (the current incarnation).
  Proc proc;
  /// What it printed, by incarnation.
  Printed printed;
  /// Tags of acknowledged messages and calls started and without a result.
  std::set<std::uint32_t> open;
  /// True after its finished line; true while its output is open.
  bool finished = false, live = false;
  /// Per channel the items taken so far, and per stream the next counter (to resume a restarted peer).
  std::uint32_t taken[3] = {}, counters[6] = {};
  /// Start lines seen.
  std::uint32_t starts = 0;
};

/// Keeps a line a peer printed and learns from it.
void Note(Side& s, std::uint32_t role, const std::string& line) {
  s.printed.back().push_back(line);
  const std::vector<std::string> w = Split(line);
  std::uint64_t v = 0;
  if (w.size() < 2U) return;
  if (w[1] == "finished") s.finished = true;
  if (w[1] == "taken" && w.size() == 3U && ParseU64(w[2], &v) && v >= 1U && v <= 3U) ++s.taken[v - 1U];
  if ((w[1] == "done" || w[1] == "result") && w.size() >= 3U && ParseU64(w[2], &v)) s.open.erase(static_cast<std::uint32_t>(v));
  if (w[1] == "start" && w.size() == 5U && ParseU64(w[2], &v)) {
    const std::uint32_t key = static_cast<std::uint32_t>(v) >> 16U;
    ++s.starts;
    if (key >= 6U * role && key < 6U * role + 6U) s.counters[key - 6U * role] = static_cast<std::uint32_t>(v & 0xFFFFU) + 1U;
    ++s.taken[key / 2U % 3U];
    if (w[3] != "be") s.open.insert(static_cast<std::uint32_t>(v));
  }
}

/// Reads what the peer printed so far without waiting; clears live at the end of its output.
void Drain(Side& s, std::uint32_t role) {
  std::string line;
  while (s.live) {
    while (s.proc.PopLine(&line)) Note(s, role, line);
    pollfd p = {s.proc.fd(), POLLIN, 0};
    if (poll(&p, 1, 0) <= 0) return;
    if (!s.proc.Fill()) {
      while (s.proc.PopLine(&line)) Note(s, role, line);
      s.live = false;
    }
  }
}

/// The command line of a peer; resume (a killed peer's side) adds what the new process continues from.
std::string Command(const RunOptions& o, std::uint32_t role, std::uint32_t local, std::uint32_t other, const Side* resume, std::uint64_t offset) {
  std::string c = o.cmd[role] + " --udp " + std::to_string(local) + " " + std::to_string(other) + " --role " + (role == 0U ? "A" : "B") + " --seed " + std::to_string(o.seed) +
                  " --messages " + std::to_string(o.messages) + " --mtu " + std::to_string(UnitSize(o)) + " --profile " + o.profile->name;
  if (resume != nullptr) {
    c += " --resume " + std::to_string(offset) + ":" + std::to_string(resume->taken[0]) + "," + std::to_string(resume->taken[1]) + "," + std::to_string(resume->taken[2]) + ":";
    for (unsigned i = 0; i < 6U; ++i) c += (i == 0U ? "" : ",") + std::to_string(resume->counters[i]);
  }
  return c;
}

/// Starts a peer process (a new incarnation); false when the program does not start.
bool Launch(Side& s, const std::string& cmd) {
  s.printed.emplace_back();
  s.finished = false;
  s.live = s.proc.Spawn(SplitCommand(cmd));
  return s.live;
}
}  // namespace

tpp_soak::Report RunUdp(const RunOptions& o) {
  const Clock::time_point t0 = Clock::now();
  const auto since = [&t0] { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count()); };
  tpp_soak::Report rep;
  rep.seed = o.seed;
  rep.profile = o.profile->name;
  rep.mtu = UnitSize(o);
  rep.scheduled = o.messages;
  tpp_soak::Ledger ledger(o.seed);
  Sink sink(ledger);
  Side sides[2];
  const std::uint32_t port[2] = {FreePort(), FreePort()};
  std::string failure = port[0] == 0U || port[1] == 0U || port[0] == port[1] ? "no free UDP port on 127.0.0.1" : "";
  for (std::uint32_t r = 0; r < 2U && failure.empty(); ++r) {
    if (!Launch(sides[r], Command(o, r, port[r], port[1U - r], nullptr, 0))) failure = "cannot start '" + o.cmd[r] + "'";
  }
  const std::uint32_t victim = static_cast<std::uint32_t>(tpp_soak::Mix(o.seed) & 1U);
  bool restarted = !o.restarts, quit_sent = false;
  std::uint64_t both_finished_at = 0, restart_due = 0;
  while (failure.empty()) {
    pollfd fds[2];
    nfds_t n = 0;
    for (const Side& s : sides) {
      if (s.live) fds[n++] = pollfd{s.proc.fd(), POLLIN, 0};
    }
    if (n > 0U) (void)poll(fds, n, 20);
    else std::this_thread::sleep_for(std::chrono::milliseconds(20));
    for (std::uint32_t r = 0; r < 2U; ++r) Drain(sides[r], r);
    if (!quit_sent && restart_due == 0U && restarted && (!sides[0].live || !sides[1].live)) failure = std::string("peer ") + (sides[0].live ? "B" : "A") + " ended before it was told to";
    if (!quit_sent && !restarted && sides[0].starts + sides[1].starts >= o.messages / 2U) {  // kill the victim now; it comes back after a moment
      Side& v = sides[victim];
      v.proc.Terminate();
      Drain(v, victim);  // what it printed before it died
      for (const std::uint32_t tag : v.open) v.printed.back().push_back(std::to_string(since()) + " done " + std::to_string(tag) + " 14");  // lost with the process
      v.open.clear();
      v.proc.Kill();
      v.live = false;
      restarted = true;
      restart_due = since() + 300U;
    } else if (restart_due != 0U && since() >= restart_due) {
      restart_due = 0;
      if (!Launch(sides[victim], Command(o, victim, port[victim], port[1U - victim], &sides[victim], since()))) failure = "cannot restart '" + o.cmd[victim] + "'";
    }
    if (!quit_sent && restarted && restart_due == 0U && sides[0].finished && sides[1].finished) {
      if (both_finished_at == 0U) both_finished_at = since();
      if (since() - both_finished_at >= 1500U) {  // let the units still held by the bad links land
        quit_sent = true;
        for (Side& s : sides) (void)s.proc.WriteLine("quit");
      }
    }
    if (quit_sent && !sides[0].live && !sides[1].live) break;
    if (since() > 60000U + 20U * o.messages) failure = std::string("timeout: the peers did not finish (finished: A ") + (sides[0].finished ? "yes" : "no") + ", B " + (sides[1].finished ? "yes" : "no") + ")";
  }
  for (Side& s : sides) {
    s.proc.Kill();
    rep.started += s.starts;
  }
  if (!failure.empty()) ledger.Fail("%s", failure.c_str());
  const Printed printed[2] = {sides[0].printed, sides[1].printed};
  AuditUdp(printed, ledger, sink, &rep);
  rep.t = ledger.Count();
  rep.vtime_ms = since();
  rep.wall_ms = static_cast<double>(since());
  rep.ok = !ledger.failed();
  rep.fail = ledger.first_fail();
  return rep;
}

}  // namespace tpp_interop
