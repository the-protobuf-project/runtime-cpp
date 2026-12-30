// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_run.cc The long run of streaming calls; see
 * stream_run.h and docs/interop.md section 8.5. @ingroup link_tests */
#include "link/tests/interop/stream/stream_run.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tpp_interop {
namespace {
/// Rounds a run may start before it gives up, and the virtual time one round may stay
/// open (a deadline of 1500 s and its margin, and some).
constexpr std::uint32_t kMaxRounds = 400;
constexpr std::uint64_t kRoundMs = 2000000;

/// The replay command of a failed seed: the same run again, with a trace.
std::string Replay(const char* self, const RunOptions& o, const char* profile,
                   const char* trace) {
  return std::string(self) + " --a '" + o.cmd[0] + "' --b '" + o.cmd[1] +
         "' --streams --seeds 1 --first-seed " + std::to_string(o.seed) + " --profile " +
         profile + " --mtu " + std::to_string(UnitSize(o)) + " --items " +
         std::to_string(o.items) + " --call-items " + std::to_string(o.call_items) +
         " --stream-window " + std::to_string(o.stream_window[0]) + "," +
         std::to_string(o.stream_window[1]) + " --trace " + trace;
}

/// One row of the table.
void PrintRow(const RunOptions& o, const StreamReport& r) {
  const StreamTally& t = r.t;
  std::printf(
      "%-13s seed %2llu W %u,%u mtu %3u: %llu request and %llu reply items, %u calls (%u "
      "ok, %u unavailable, %u deadline, %u busy, %u stream failed), %u lost "
      "%u opened, "
      "bad link: %llu units, %llu dropped %llu repeated %llu reordered %llu delayed %llu "
      "corrupted, %llu s virtual, %.1f s wall\n",
      o.profile->name, static_cast<unsigned long long>(o.seed), o.stream_window[0],
      o.stream_window[1], r.mtu, static_cast<unsigned long long>(t.req_items),
      static_cast<unsigned long long>(t.rep_items), t.calls, t.ok, t.unavailable,
      t.deadline, t.busy, t.stream_failed, r.lost, r.opened,
      static_cast<unsigned long long>(r.bad.in),
      static_cast<unsigned long long>(r.bad.dropped),
      static_cast<unsigned long long>(r.bad.repeated),
      static_cast<unsigned long long>(r.bad.reordered),
      static_cast<unsigned long long>(r.bad.delayed),
      static_cast<unsigned long long>(r.bad.corrupted),
      static_cast<unsigned long long>(r.vtime_ms / 1000U), r.wall_ms / 1000.0);
}
}  // namespace

/// Reads "A" or "A,B" (each at most 15) into the stream windows w of the two sides.
/// @return false when text does not fit
bool ParseWindows(const char* text, std::uint32_t w[2]) {
  char* end = nullptr;
  const unsigned long a = std::strtoul(text, &end, 10);
  const unsigned long b = *end == ',' ? std::strtoul(end + 1, &end, 10) : a;
  if (*end != '\0' || a > 15UL || b > 15UL || *text == '\0' || *text == ',') {
    return false;
  }
  w[0] = static_cast<std::uint32_t>(a), w[1] = static_cast<std::uint32_t>(b);
  return true;
}

/// Runs one seed of streaming calls, round after round, until both directions carried
/// o.items items or it fails. @return the report of the run
StreamReport RunStreamSeed(const RunOptions& o) {
  const auto t0 = std::chrono::steady_clock::now();
  StreamReport rep;
  rep.mtu = UnitSize(o);
  World w(o);
  StreamApp app(&w, o.call_items);
  if (!w.Start()) {
    rep.fail = w.error();
  } else {
    std::uint64_t round_start = w.now();
    for (;;) {
      if (app.Idle()) {
        if (app.tally.req_items >= o.items && app.tally.rep_items >= o.items) {
          break;
        }
        if (rep.rounds >= kMaxRounds) {
          app.fail = "rounds used up before the target: " + std::to_string(rep.rounds);
          break;
        }
        app.NextRound(), ++rep.rounds, round_start = w.now();
      }
      if (!w.Settle(&app) || !app.fail.empty()) {
        break;
      }
      if (app.Idle()) {
        continue;
      }
      if (w.now() > round_start + kRoundMs) {
        app.fail = "a round stayed open for " + std::to_string(kRoundMs / 1000U) +
                   " s of virtual time";
        break;
      }
      if (!w.Advance(UINT64_MAX)) {
        app.fail = "stuck: no timer anywhere and a call is open";
        break;
      }
    }
    const StreamTally& t = app.tally;
    if (app.fail.empty() && !w.dead() &&
        t.ok + t.unavailable + t.deadline + t.busy != t.calls) {
      app.fail = "a call ended with a status that is not counted";
    }
    rep.fail = w.dead() ? w.error() : app.fail;
    w.Stop();
  }
  rep.t = app.tally, rep.opened = w.opened[0] + w.opened[1],
  rep.lost = w.lost[0] + w.lost[1], rep.bad = w.Bad(), rep.vtime_ms = w.now() - kStart;
  rep.wall_ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
          .count();
  return rep;  // NOLINT(clang-analyzer-core.StackAddressEscape): numbers and a text of
               // its own, no address
}

/// Runs seeds of streaming calls from first for each profile (or the one named) and
/// prints a row for each, with a replay command for a failure. @return 0 when all passed,
/// 1 otherwise
int RunStreamSeeds(const RunOptions& base, std::uint64_t seeds, std::uint64_t first,
                   const char* profile, const char* self, const char* trace) {
  std::printf(
      "Interop streams (lockstep, virtual time): %llu seeds from %llu, at least %u items "
      "in each direction per run, stream windows %u and %u. Peers: A '%s', B "
      "'%s'.\n",
      static_cast<unsigned long long>(seeds), static_cast<unsigned long long>(first),
      base.items, base.stream_window[0], base.stream_window[1], base.cmd[0].c_str(),
      base.cmd[1].c_str());
  int failures = 0;
  for (unsigned p = 0; p < tpp_soak::kProfileCount; ++p) {
    const tpp_soak::Profile& pr = tpp_soak::Profiles()[p];
    if (std::strcmp(profile, "all") != 0 && std::strcmp(profile, pr.name) != 0) {
      continue;
    }
    for (std::uint64_t s = first; s < first + seeds; ++s) {
      RunOptions o = base;
      o.seed = s;
      o.profile = &pr;
      if (o.trace != nullptr) {
        std::fprintf(o.trace, "# seed %llu profile %s\n",
                     static_cast<unsigned long long>(s), pr.name);
      }
      const StreamReport r = RunStreamSeed(o);
      PrintRow(o, r);
      std::fflush(stdout);
      if (r.fail.empty()) {
        continue;
      }
      ++failures;
      std::printf("FAIL seed %llu profile %s messages 0 mtu %u: %s\n",
                  static_cast<unsigned long long>(s), pr.name, r.mtu, r.fail.c_str());
      std::printf(
          "replay (lockstep, virtual time, byte for byte): %s\n",
          Replay(self, o, pr.name, trace != nullptr ? trace : "replay.trace").c_str());
    }
  }
  std::printf("%s\n", failures == 0 ? "all checks passed" : "CHECKS FAILED");
  return failures == 0 ? 0 : 1;
}

}  // namespace tpp_interop
