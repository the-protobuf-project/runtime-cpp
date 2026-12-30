// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/runs/run_udp.cc One seed over real UDP on localhost in real
 * time: the orchestrator generates and paces the traffic, the two peer processes run
 * their own sockets and clocks. See rt_run.h and docs/interop.md section 6.
 * @ingroup link_tests */
#include <algorithm>
#include <cinttypes>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/runs/rt_run.h"
#include "link/tests/soak/rng.h"
#include "link/drivers/udp/udp.h"

namespace tpp_interop {
/// A UDP port on 127.0.0.1 that is free now, 0 when none can be opened.
std::uint32_t FreeUdpPort() {
  tpp_host_udp u;
  if (tpp_host_udp_open(&u, "127.0.0.1", 0, 0) != TPP_LINK_OK) {
    return 0;
  }
  const std::uint32_t p = tpp_host_udp_port(&u);
  tpp_host_udp_close(&u);
  return p;
}

/// The init line of a real-time peer of role with unit, flags, max_message and seed.
std::string RtInitLine(int role, std::uint32_t unit, std::uint32_t flags,
                       std::uint32_t max_message, std::uint64_t seed) {
  return std::string("init ") + (role == 0 ? "A " : "B ") + std::to_string(unit) + " " +
         std::to_string(flags) + " " + std::to_string(tpp_soak::kChannels + 1U) + " " +
         std::to_string(max_message) + " 2 3 4 " + std::to_string(tpp_soak::kNames) +
         " " + std::to_string(seed);
}

namespace {
/// The schedule of o, stretched or squeezed in time so that its messages come at o.rate
/// per second (bursts and quiet moments keep their shape).
std::vector<tpp_soak::Item> Schedule(const RunOptions& o) {
  std::vector<tpp_soak::Item> v =
      tpp_soak::MakeSchedule(o.seed, o.messages, kStart, true);
  if (o.until != 0U && o.until < v.size()) {
    v.resize(o.until);
  }
  const std::uint64_t span =
      v.empty() ? 1U : std::max<std::uint64_t>(v.back().t - kStart, 1U);
  const std::uint64_t total =
      static_cast<std::uint64_t>(v.size()) * 1000U / std::max<std::uint32_t>(o.rate, 1U);
  for (tpp_soak::Item& it : v) {
    it.t = kStart + (it.t - kStart) * total / span;
  }
  return v;
}

}  // namespace

/// A real-time run of o, its clock starting now; the bound of an ending line is 120 s
/// unless o gives one.
RtRun::RtRun(const RunOptions& o)
    : o_(o),
      ledger_(o.seed),
      sink_(ledger_),
      feed_(Schedule(o), -1),
      t0_(std::chrono::steady_clock::now()) {
  bound_ms_ = o.bound_ms != 0U
                  ? o.bound_ms
                  : 120000U;  // a queue of at most --window commands behind a harsh link,
                              // then a call deadline of up to 30 s
}

/// The wall time of the run in ms.
std::uint64_t RtRun::Ms() const {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - t0_)
                                        .count());
}

/// Writes one line of the trace: the time, peer s, the direction dir (> or <) and text.
void RtRun::Trace(int s, char dir, const std::string& text) const {
  if (o_.trace != nullptr) {
    std::fprintf(o_.trace, "%" PRIu64 " %c %c %s\n", Ms(), s == 0 ? 'A' : 'B', dir,
                 text.c_str());
  }
}

/// Starts peer s on its ports and sends its init line (a new seed for a restarted one).
/// @return false, failing the ledger, when it does not start
bool RtRun::Launch(int s) {
  RtSide& me = side_[s];
  me.banner = me.down = false;
  me.open.clear();
  sink_.Rebase(s, me.incarnation * 1000000U);
  std::string cmd = o_.cmd[s] + (o_.can ? " --can-udp " : " --udp ") +
                    std::to_string(port_[s]) + " " + std::to_string(port_[1 - s]);
  if (o_.can) {
    cmd += o_.fd ? " --fd" : "";
  } else if (o_.profile != NoProfile()) {
    cmd += std::string(" --bad ") +
           o_.profile->name;  // over CAN frames the peers have no bad link
  }
  me.live = me.proc.Spawn(SplitCommand(cmd));
  if (!me.live) {
    ledger_.Fail("cannot start '%s'", cmd.c_str());
    return false;
  }
  // A restarted process gets a new SEED word, so that its nonces differ from those of the
  // incarnation that died.
  const std::string init = RtInitLine(
      s, UnitSize(o_), o_.can ? 5U : 1U, tpp_soak::kMaxMessage,
      me.incarnation == 0U ? o_.seed : tpp_soak::Mix(o_.seed + me.incarnation));
  Trace(s, '>', init);
  (void)me.proc.WriteLine(init);
  return true;
}

/// Kills peer s, reads what it printed, and ends its open commands with UNAVAILABLE.
void RtRun::Kill(int s) {
  RtSide& me = side_[s];
  me.proc.Terminate();  // SIGKILL; what it printed before it died stays readable
  while (me.live) {
    Read(s);
  }
  for (const auto& [tag, op] : me.open) {  // lost with the process
    if (op.kind == 'b') {
      continue;
    }
    Trace(s, '<', "done " + std::to_string(tag) + " 14 (the process was killed)");
    ledger_.OnResult(tag >> 16U, tag & 0xFFFFU, 14, nullptr, 0);
  }
  me.open.clear();
  me.proc.Kill();
  me.down = true;
  ++me.incarnation;
}

/// Runs the seed: both peers, the paced traffic, one kill and restart when asked, then
/// quit. @return the report of the run
tpp_soak::Report RtRun::Run() {
  rep_.seed = o_.seed;
  rep_.profile = o_.profile->name;
  rep_.mtu = UnitSize(o_);
  rep_.scheduled = o_.until != 0U && o_.until < o_.messages ? o_.until : o_.messages;
  port_[0] = FreeUdpPort();
  port_[1] = FreeUdpPort();
  if (port_[0] == 0U || port_[1] == 0U || port_[0] == port_[1]) {
    ledger_.Fail("no free UDP port on 127.0.0.1");
  }
  for (int s = 0; s < 2 && !ledger_.failed(); ++s) {
    (void)Launch(s);
  }
  const int victim = static_cast<int>(tpp_soak::Mix(o_.seed) & 1U);
  bool restarted = !o_.restarts;
  std::uint64_t restart_at = 0, quiet_since = 0, quit_at = 0;
  const std::uint64_t limit =
      (feed_.EndTime() - kStart) + 120000U +
      std::uint64_t{100U} *
          o_.messages;  // only a hang gets here: every command has its own bound
  while (!ledger_.failed()) {
    Pump(5);
    ledger_.now_ms = Ms();
    if (!quit_) {
      started_ += feed_.Pump(kStart + Ms(),
                             [this](const tpp_soak::Item& it) { return Issue(it); });
      if (!feed_.error.empty()) {
        ledger_.Fail("%s", feed_.error.c_str());
      }
      Watch();
      if (!restarted &&
          started_ >=
              o_.messages / 2U) {  // kill the victim now; it comes back after a moment
        Kill(victim);
        restarted = true;
        restart_at = Ms() + 300U;
      } else if (restart_at != 0U && Ms() >= restart_at) {
        restart_at = 0;
        (void)Launch(victim);
      }
      if (restarted && restart_at == 0U && feed_.Done() && ledger_.pending() == 0U &&
          Quiet()) {
        quiet_since = quiet_since != 0U ? quiet_since : Ms();
        if (Ms() - quiet_since >=
            (o_.profile == NoProfile()
                 ? 300U
                 : 1500U)) {  // let the units still held by the bad links land
          quit_ = true;
          quit_at = Ms();
          for (int s = 0; s < 2; ++s) {
            Trace(s, '>', "quit");
            (void)side_[s].proc.WriteLine("quit");
          }
        }
      } else {
        quiet_since = 0;
      }
    } else if (!side_[0].live && !side_[1].live) {
      break;
    } else if (Ms() - quit_at > 5000U) {
      ledger_.Fail("a peer did not exit within 5 s of quit");
    }
    if (Ms() > limit) {
      ledger_.Fail("timeout: the traffic did not finish within %" PRIu64 " ms", limit);
    }
  }
  for (RtSide& s : side_) {
    s.proc.Kill();
  }
  ledger_.Audit();
  rep_.started = started_;
  rep_.t = ledger_.Count();
  for (int s = 0; s < 2; ++s) {
    rep_.opened += sink_.opened[s];
    for (unsigned i = 1; i < 6U; ++i) {
      rep_.lost[i] += sink_.lost[s][i];
    }
  }
  rep_.wall_ms = static_cast<double>(Ms());
  rep_.vtime_ms =
      Ms();  // the table's "v-time" column holds the wall time of a real-time run
  rep_.ok = !ledger_.failed();
  rep_.fail = ledger_.first_fail();
  return rep_;
}

/// Runs one seed of o over UDP in real time. @return the report of the run
tpp_soak::Report RunUdp(const RunOptions& o) {
  RtRun run(o);
  return run.Run();
}

}  // namespace tpp_interop
