// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/jump_cases.h The cases of the forward-jump tests
 * (forward_jump_test.cc, forward_jump_calls_test.cc) and the line each one prints.
 * @ingroup link_tests */
#ifndef TPP_TESTS_SESSION_JUMP_CASES_H_
#define TPP_TESTS_SESSION_JUMP_CASES_H_

#include <cstdint>
#include <cstdio>

#include "link/tests/session/jump_rig.h"

namespace tpp_test {

/// One sleep: how long, and which clock jumps.
struct JumpCase {
  std::uint64_t ms;  ///< The size of the jump in milliseconds.
  Sleeper who;       ///< The clock that jumps.
};

/// 100 ms, 5 s, 60 s and 1 h, each for both clocks and for the clock of a alone; then the
/// sizes around the 32 bits of the stored times (2^31 - 1 ms, 2^31 ms, 2^32 ms, 2^32 ms
/// and 5 s, 2^40 ms), for both clocks.
inline constexpr JumpCase kJumpCases[13] = {{100, Sleeper::kBoth},
                                            {100, Sleeper::kA},
                                            {5000, Sleeper::kBoth},
                                            {5000, Sleeper::kA},
                                            {60000, Sleeper::kBoth},
                                            {60000, Sleeper::kA},
                                            {3600000, Sleeper::kBoth},
                                            {3600000, Sleeper::kA},
                                            {0x7FFFFFFFULL, Sleeper::kBoth},
                                            {0x80000000ULL, Sleeper::kBoth},
                                            {0x100000000ULL, Sleeper::kBoth},
                                            {0x100001388ULL, Sleeper::kBoth},
                                            {0x10000000000ULL, Sleeper::kBoth}};

/// The code of the first result of an end, or 99 when it has none.
inline std::uint32_t First(const JumpEnd& e) {
  return e.results.empty() ? 99U : e.results.front();
}

/// How many sessions both sides lost, together.
inline std::uint32_t Lost(JumpPair& p) {
  return p.a.Count(&tpp_link_counters::sessions_lost) +
         p.b.Count(&tpp_link_counters::sessions_lost);
}

/// Prints the line of the table for a case: the states, the counters and the first
/// results of both sides.
inline void Row(const char* what, const JumpCase& c, JumpPair& p) {
  std::printf(
      "%-7s %8llu ms %-6s | state %u/%u | retransmits %u/%u | lost %u/%u | opened %u/%u "
      "| expired %u/%u | results %zu/%zu first %u/%u | delivered %u/%u\n",
      what, static_cast<unsigned long long>(c.ms),
      c.who == Sleeper::kA        ? "A only"
      : c.who == Sleeper::kAKeeps ? "A keeps"
                                  : "both",
      tpp_link_get_state(p.a.l()), tpp_link_get_state(p.b.l()),
      p.a.Count(&tpp_link_counters::retransmits),
      p.b.Count(&tpp_link_counters::retransmits),
      p.a.Count(&tpp_link_counters::sessions_lost),
      p.b.Count(&tpp_link_counters::sessions_lost),
      p.a.Count(&tpp_link_counters::sessions_opened),
      p.b.Count(&tpp_link_counters::sessions_opened),
      p.a.Count(&tpp_link_counters::calls_expired),
      p.b.Count(&tpp_link_counters::calls_expired), p.a.results.size(),
      p.b.results.size(), First(p.a), First(p.b), p.a.delivered, p.b.delivered);
}

}  // namespace tpp_test

#endif  // TPP_TESTS_SESSION_JUMP_CASES_H_
