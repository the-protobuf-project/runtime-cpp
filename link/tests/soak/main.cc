// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/main.cc The soak binary: --seeds N [--first-seed S] [--messages
 * N] [--profile mild|harsh|reorder-heavy|all] [--mtu N] [--calls 0|1].
 * @ingroup link_tests */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "link/tests/soak/sim.h"

namespace {
/// Prints the usage and returns the exit code of a bad command line.
int Usage() {
  std::fprintf(stderr,
               "usage: soak [--seeds N] [--first-seed S] [--messages N] [--profile "
               "mild|harsh|reorder-heavy|all] [--mtu N] [--calls 0|1]\n");
  return 2;
}
}  // namespace

/// Runs the soak over the seeds and profiles of the arguments and prints a row per seed;
/// 0 when every seed passed, 1 otherwise.
int main(int argc, char* const* argv) {
  std::uint64_t seeds = 5, first = 1, messages = 10000, mtu = 0, calls = 1;
  const char* profile = "all";
  for (int i = 1; i < argc; i += 2) {
    const char* a = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : nullptr;
    if (v == nullptr) {
      return Usage();
    }
    if (std::strcmp(a, "--seeds") == 0) {
      seeds = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--first-seed") == 0) {
      first = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--messages") == 0) {
      messages = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--mtu") == 0) {
      mtu = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--calls") == 0) {
      calls = std::strtoull(v, nullptr, 10);
    } else if (std::strcmp(a, "--profile") == 0) {
      profile = v;
    } else {
      return Usage();
    }
  }
  if (messages == 0U || messages > 65000U || (mtu != 0U && mtu < 24U) ||
      (std::strcmp(profile, "all") != 0 && tpp_soak::FindProfile(profile) == nullptr)) {
    return Usage();
  }
  std::printf(
      "Soak: %llu seeds from %llu, %llu messages per run. Rates per mille: "
      "drop/repeat/reorder/delay/corrupt, delay range.\n",
      static_cast<unsigned long long>(seeds), static_cast<unsigned long long>(first),
      static_cast<unsigned long long>(messages));
  for (unsigned p = 0; p < tpp_soak::kProfileCount; ++p) {
    const tpp_soak::Profile& pr = tpp_soak::Profiles()[p];
    if (std::strcmp(profile, "all") == 0 || std::strcmp(profile, pr.name) == 0) {
      std::printf("- %s: %u/%u/%u/%u/%u, delay %u..%u ms\n", pr.name, pr.rates.drop,
                  pr.rates.repeat, pr.rates.reorder, pr.rates.delay, pr.rates.corrupt,
                  pr.delay_min_ms, pr.delay_max_ms);
    }
  }
  tpp_soak::PrintHeader();
  int failures = 0;
  std::uint32_t skipped = 0;
  for (unsigned p = 0; p < tpp_soak::kProfileCount; ++p) {
    const tpp_soak::Profile& pr = tpp_soak::Profiles()[p];
    if (std::strcmp(profile, "all") != 0 && std::strcmp(profile, pr.name) != 0) {
      continue;
    }
    for (std::uint64_t s = first; s < first + seeds; ++s) {
      tpp_soak::Options o;
      o.seed = s;
      o.profile = &pr;
      o.messages = static_cast<std::uint32_t>(messages);
      o.mtu = static_cast<std::uint32_t>(mtu);
      o.calls = calls != 0U;
      const tpp_soak::Report r = tpp_soak::RunSeed(o);
      tpp_soak::PrintRow(r);
      std::fflush(stdout);  // a crash must not lose the rows already printed
      skipped += r.skipped_calls;
      if (r.step_errors != 0U) {
        std::printf("note: seed %llu: %u pump steps returned an error\n",
                    static_cast<unsigned long long>(s), r.step_errors);
      }
      if (!r.ok) {
        ++failures;
        std::printf("FAIL seed %llu profile %s messages %llu mtu %u: %s\n",
                    static_cast<unsigned long long>(s), pr.name,
                    static_cast<unsigned long long>(messages), r.mtu, r.fail.c_str());
      }
    }
  }
  if (skipped != 0U) {
    std::printf(
        "calls skipped at run time: %u (tpp_link_call returned TPP_LINK_E_UNSUPPORTED)\n",
        skipped);
  }
  std::printf("%s\n", failures == 0 ? "all checks passed" : "CHECKS FAILED");
  return failures == 0 ? 0 : 1;
}
