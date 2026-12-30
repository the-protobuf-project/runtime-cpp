// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/main.cc The orchestrator: --a CMD --b CMD [--seeds N]
 * [--first-seed S] [--messages M] [--profile mild|harsh|reorder-heavy|all] [--mtu N]
 * [--restarts 0|1] [--trace FILE] [--until K] [--udp [--rate N] [--bound MS] [--window
 * N]] | --scenario NAME|all | --streams [--items N] [--call-items N] [--stream-window
 * A[,B]]. See docs/interop.md sections 4 to 6 and 8. @ingroup link_tests */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <signal.h>
#include <string>

#include "link/tests/interop/rig/run.h"
#include "link/tests/interop/rig/script.h"
#include "link/tests/interop/stream/stream_run.h"

namespace {
/// Prints the usage and returns the exit code of a bad command line.
int Usage() {
  std::fprintf(
      stderr,
      "usage: interop [--a CMD] [--b CMD] [--seeds N] [--first-seed S] [--messages M] "
      "[--profile mild|harsh|reorder-heavy|all] [--mtu N]\n"
      "               [--restarts 0|1] [--trace FILE] [--until K] [--udp [--rate N] "
      "[--bound MS] [--window N]] [--can [--fd]]\n"
      "       interop [--a CMD] [--b CMD] --can-script [--fd] [--mtu N]      the "
      "scripted run over CAN frames (big messages, calls, a ping)\n"
      "       interop [--a CMD] [--b CMD] --scenario NAME|all [--first-seed S]      "
      "scripted streaming scenarios (docs/interop.md section 8.5)\n"
      "       interop [--a CMD] [--b CMD] --streams [--seeds N] [--first-seed S] "
      "[--profile P] [--mtu N] [--items N] [--call-items N] [--stream-window A[,B]]\n"
      "  CMD is a peer command line (default: the peer next to this program)\n"
      "  --udp: real time over UDP (the peers get \"--udp LOCAL PEER\" added; --profile "
      "none = no bad link, default mild; --rate = messages per second,\n"
      "         default 500; --bound = wall-clock ms for every command to end, default "
      "120000; --window = commands per peer and channel\n"
      "         without an ending line, default 8)\n"
      "  --can: real time over CAN frames in UDP datagrams (the peers get \"--can-udp "
      "LOCAL PEER [--fd]\", FLAGS 5, unit 244, no bad link); --fd: CAN FD "
      "frames\n");
  return 2;
}

/// The directory part of a path, with a trailing slash ("" when there is none).
std::string Dir(const char* path) {
  const std::string p = path;
  const std::size_t at = p.rfind('/');
  return at == std::string::npos ? "" : p.substr(0, at + 1U);
}

/// The command that replays a failed seed (the lockstep run, whatever mode failed; a run
/// without a bad link is replayed with mild).
std::string Replay(const char* self, const tpp_interop::RunOptions& o,
                   const tpp_soak::Report& r, const char* trace) {
  return std::string(self) + " --a '" + o.cmd[0] + "' --b '" + o.cmd[1] +
         "' --seeds 1 --first-seed " + std::to_string(r.seed) + " --messages " +
         std::to_string(o.messages) + " --profile " +
         (o.profile == tpp_interop::NoProfile() ? "mild" : o.profile->name) + " --mtu " +
         std::to_string(r.mtu) + " --restarts " + (o.restarts ? "1" : "0") +
         (o.until != 0U ? " --until " + std::to_string(o.until) : "") + " --trace " +
         trace;
}
}  // namespace

/// Runs the orchestrator: reads the options, then runs the CAN script, the scenarios, the
/// stream seeds or the seeds of each profile. @return 0 when every check passed, 1 when
/// one failed, 2 for a bad command line
int main(int argc, char* const* argv) {
  signal(SIGPIPE, SIG_IGN);  // a peer that died must not kill us
  tpp_interop::RunOptions base;
  base.cmd[0] = base.cmd[1] = Dir(argv[0]) + "peer";
  std::uint64_t seeds = 1, first = 1, messages = 2000, mtu = 0, until = 0, restarts = 0,
                rate = 500, bound = 0, window = 8;
  const char *profile = nullptr, *trace = nullptr;
  bool udp = false, streams = false, script = false;
  const char *scenario = nullptr, *windows = nullptr;
  std::uint64_t items = 10000, call_items = 1000;
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    if (std::strcmp(a, "--udp") == 0) {
      udp = true;
      continue;
    }
    if (std::strcmp(a, "--streams") == 0) {
      streams = true;
      continue;
    }
    if (std::strcmp(a, "--can") == 0 || std::strcmp(a, "--can-script") == 0 ||
        std::strcmp(a, "--fd") == 0) {  // real time over CAN frames
      (std::strcmp(a, "--fd") == 0 ? base.fd : base.can) = true;
      script = script || std::strcmp(a, "--can-script") == 0;
      continue;
    }
    const char* v = i + 1 < argc ? argv[++i] : nullptr;
    if (v == nullptr) {
      return Usage();
    }
    if (std::strcmp(a, "--a") == 0) {
      base.cmd[0] = v;
    } else if (std::strcmp(a, "--b") == 0) {
      base.cmd[1] = v;
    } else if (std::strcmp(a, "--seeds") == 0) {
      seeds = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--first-seed") == 0) {
      first = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--messages") == 0) {
      messages = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--mtu") == 0) {
      mtu = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--restarts") == 0) {
      restarts = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--rate") == 0) {
      rate = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--bound") == 0) {
      bound = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--window") == 0) {
      window = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--until") == 0) {
      until = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--profile") == 0) {
      profile = v;
    } else if (std::strcmp(a, "--trace") == 0) {
      trace = v;
    } else if (std::strcmp(a, "--scenario") == 0) {
      scenario = v;
    } else if (std::strcmp(a, "--items") == 0) {
      items = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--call-items") == 0) {
      call_items = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--stream-window") == 0) {
      windows = v;
    } else {
      return Usage();
    }
  }
  udp = udp || base.can;  // --can is real time too
  if (profile == nullptr) {
    profile =
        base.can ? "none"
                 : (udp ? "mild"
                        : "all");  // real time is slow: one profile unless told otherwise
  }
  if (messages == 0U || messages > 65000U || (mtu != 0U && mtu < 24U) || restarts > 1U ||
      rate == 0U || rate > 100000U || bound > 3600000U || window == 0U ||
      window > 4096U || (base.fd && !base.can) ||
      (base.can && std::strcmp(profile, "none") != 0) ||
      (std::strcmp(profile, "all") != 0 && tpp_soak::FindProfile(profile) == nullptr &&
       !(udp && std::strcmp(profile, "none") == 0))) {
    return Usage();
  }
  if (items == 0U || items > 10000000U || call_items < 2U || call_items > 100000U ||
      (streams && (udp || scenario != nullptr)) ||
      (windows != nullptr && !tpp_interop::ParseWindows(windows, base.stream_window))) {
    return Usage();
  }
  base.items = static_cast<std::uint32_t>(items);
  base.call_items = static_cast<std::uint32_t>(call_items);
  base.messages = static_cast<std::uint32_t>(messages);
  base.mtu = static_cast<std::uint32_t>(mtu);
  base.until = static_cast<std::uint32_t>(until);
  base.restarts = restarts != 0U;
  base.rate = static_cast<std::uint32_t>(rate);
  base.bound_ms = static_cast<std::uint32_t>(bound);
  base.window = static_cast<std::uint32_t>(window);
  if (trace != nullptr) {
    base.trace = std::fopen(trace, "w");
  }
  if (trace != nullptr && base.trace == nullptr) {
    std::fprintf(stderr, "interop: cannot write %s\n", trace);
    return 2;
  }
  if (script) {  // the scripted run over CAN frames
    std::printf("Interop script over CAN %s frames, real time. Peers: A '%s', B '%s'.\n",
                base.fd ? "FD" : "classic", base.cmd[0].c_str(), base.cmd[1].c_str());
    return tpp_interop::RunCanScript(base);
  }
  if (scenario != nullptr) {
    base.scenario = scenario, base.seed = first, base.profile = tpp_interop::NoProfile();
    std::printf(
        "Interop scenarios (lockstep, virtual time): %s. Peers: A '%s', B '%s'.\n",
        scenario, base.cmd[0].c_str(), base.cmd[1].c_str());
    const int failed = tpp_interop::RunScenarios(base);
    std::printf("%s\n", failed == 0 ? "all checks passed" : "CHECKS FAILED");
    return failed == 0 ? 0 : 1;
  }
  if (streams) {
    return tpp_interop::RunStreamSeeds(base, seeds, first, profile, argv[0], trace);
  }
  std::printf(
      "Interop (%s): %llu seeds from %llu, %llu messages per run, restarts %llu. Peers: "
      "A '%s', B '%s'. Rates per mille: drop/repeat/reorder/delay/corrupt, "
      "delay range.\n",
      udp ? "UDP, real time" : "lockstep, virtual time",
      static_cast<unsigned long long>(seeds), static_cast<unsigned long long>(first),
      static_cast<unsigned long long>(messages),
      static_cast<unsigned long long>(restarts), base.cmd[0].c_str(),
      base.cmd[1].c_str());
  tpp_soak::PrintHeader();
  int failures = 0;
  for (unsigned p = 0; p < tpp_soak::kProfileCount + 1U; ++p) {
    const tpp_soak::Profile& pr =
        p < tpp_soak::kProfileCount ? tpp_soak::Profiles()[p] : *tpp_interop::NoProfile();
    if (std::strcmp(profile, "all") == 0 ? p == tpp_soak::kProfileCount
                                         : std::strcmp(profile, pr.name) != 0) {
      continue;
    }
    for (std::uint64_t s = first; s < first + seeds; ++s) {
      tpp_interop::RunOptions o = base;
      o.seed = s;
      o.profile = &pr;
      if (o.trace != nullptr) {
        std::fprintf(o.trace, "# seed %llu profile %s\n",
                     static_cast<unsigned long long>(s), pr.name);
      }
      const tpp_soak::Report r =
          udp ? tpp_interop::RunUdp(o) : tpp_interop::RunLockstep(o);
      tpp_soak::PrintRow(r);
      std::fflush(stdout);
      if (r.ok) {
        continue;
      }
      ++failures;
      std::printf("FAIL seed %llu profile %s messages %u mtu %u: %s\n",
                  static_cast<unsigned long long>(s), pr.name, o.messages, r.mtu,
                  r.fail.c_str());
      std::printf(
          "replay (lockstep, virtual time, byte for byte): %s\n",
          Replay(argv[0], o, r, trace != nullptr ? trace : "replay.trace").c_str());
    }
  }
  if (base.trace != nullptr) {
    std::fclose(base.trace);
  }
  std::printf("%s\n", failures == 0 ? "all checks passed" : "CHECKS FAILED");
  return failures == 0 ? 0 : 1;
}
