// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenarios.cc The list of scenarios and their
 * runner; see script.h and docs/interop.md section 8.5. @ingroup link_tests */
#include <cstdio>
#include <cstring>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {
namespace {
/// A link that loses nothing and delays every unit by 50 ms (the cancel and deadline
/// scenarios need units in flight).
const tpp_soak::Profile kLatency = {"latency", {0, 0, 0, 1000, 0}, 50, 50, 1};

/// Runs one scenario with the caller on side caller; false (and the failure printed) when
/// it failed.
bool RunOne(const RunOptions& base, const Scenario& sc, int caller) {
  RunOptions o = base;
  o.profile = sc.latency ? &kLatency : NoProfile();
  Script s(o, sc.window_caller, sc.window_callee, caller);
  if (sc.closed ? s.Start() : s.Open()) {
    sc.run(s);
    s.Quiet(
        1000);  // whatever is still in flight arrives: a stray line or a dead peer shows
  }
  const bool ok = s.fail().empty();
  std::printf("scenario %-22s caller %c, windows %u and %u, link %-7s: %s%s\n", sc.name,
              caller == 0 ? 'A' : 'B', sc.window_caller, sc.window_callee,
              o.profile->name, ok ? "ok" : "FAIL: ", ok ? "" : s.fail().c_str());
  return ok;
}
}  // namespace

/// Every scenario, in the order they run, built once.
const std::vector<Scenario>& AllScenarios() {
  static const std::vector<Scenario> kAll = [] {
    std::vector<Scenario> v;
    AddShapeScenarios(&v);
    AddFlowScenarios(&v);
    AddEndScenarios(&v);
    AddSecurityScenarios(&v);
    return v;
  }();
  return kAll;
}

/// Runs the scenario o names, or with "all" every one that opens, once with each side as
/// the caller. @return how many runs failed (1 when no scenario has the name)
int RunScenarios(const RunOptions& o) {
  int failed = 0, run = 0;
  for (const Scenario& sc : AllScenarios()) {
    if (o.scenario == "all" ? sc.closed : o.scenario != sc.name) {
      continue;  // the scenarios of peers that must not open run by name only
    }
    for (int caller = 0; caller < 2; ++caller) {
      ++run;
      failed += RunOne(o, sc, caller) ? 0 : 1;
    }
  }
  if (run == 0) {
    std::printf("no scenario called '%s'\n", o.scenario.c_str()), failed = 1;
  }
  std::printf("%d scenario runs, %d failed\n", run, failed);
  return failed;
}

}  // namespace tpp_interop
