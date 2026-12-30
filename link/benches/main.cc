// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/benches/main.cc The benchmark binary: prints a Markdown table for packet
 * sizes 20, 244, 1400 and message sizes 16, 200, 1024, acknowledged and best effort.
 * Options: --messages N (per cell, default 20000). @ingroup link_benches */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "link/benches/bench.h"
#include "link/benches/flags.h"

/// Runs every cell and prints a table of what each measured, then the build flags.
/// @param argc the arguments' count @param argv the arguments: --messages N @return 0
/// when every cell passed, 1 when one failed, 2 for bad arguments
int main(int argc, char* const* argv) {
  std::uint32_t messages = 20000;
  for (int i = 1; i < argc; i += 2) {
    if (i + 1 >= argc || std::strcmp(argv[i], "--messages") != 0) {
      std::fprintf(stderr, "usage: bench [--messages N]\n");
      return 2;
    }
    messages = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  static const std::uint32_t kPackets[3] = {20, 244, 1400};
  static const std::uint32_t kSizes[3] = {16, 200, 1024};
  std::printf(
      "Clean pair, all four transport facts (no CRC trailer, no progress ACKs), %u "
      "messages per cell after a warm-up of a tenth.\n\n",
      messages);
  std::printf(
      "| packet (B) | message (B) | mode | messages/s | payload MB/s | mean (us) | "
      "median (us) | p99 (us) |\n");
  std::printf("|---:|---:|---|---:|---:|---:|---:|---:|\n");
  int failed = 0;
  for (std::uint32_t p : kPackets) {
    for (std::uint32_t s : kSizes) {
      for (int ack = 1; ack >= 0; --ack) {
        const tpp_bench::CellResult r = tpp_bench::RunCell({p, s, ack != 0}, messages);
        failed += r.ok ? 0 : 1;
        std::printf("| %u | %u | %s | %.0f | %.2f | %.2f | %.2f | %.2f |%s\n", p, s,
                    ack != 0 ? "acknowledged" : "best effort", r.msgs_per_s, r.mb_per_s,
                    r.mean_us, r.median_us, r.p99_us, r.ok ? "" : " FAILED");
      }
    }
  }
  std::printf(
      "\nLatency is the time from the tpp_link_publish call to the delivery callback of "
      "the other end (steady_clock, includes the clock reads).\n");
  std::printf(
      "Acknowledged: one message in flight, one publish per round of pump steps. Best "
      "effort: up to tx_slots (4) messages are published before each round, so "
      "the later ones also wait for it.\n");
  std::printf("Compiler: %s\n", __VERSION__);
  std::printf("C++ flags: %s\n", TPP_BENCH_CXXFLAGS);
  std::printf("C flags (core and host libraries): %s\n", TPP_BENCH_CFLAGS);
  std::printf("Build: -c %s; this binary %s optimised (__OPTIMIZE__), NDEBUG %s\n",
              TPP_BENCH_MODE,
#ifdef __OPTIMIZE__
              "is",
#else
              "is NOT",
#endif
#ifdef NDEBUG
              "set"
#else
              "not set"
#endif
  );
  return failed == 0 ? 0 : 1;
}
