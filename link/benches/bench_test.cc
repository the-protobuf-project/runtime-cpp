// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/benches/bench_test.cc Smoke test of the benchmark: a small cell of each
 * mode delivers every message intact. @ingroup link_benches */
#include "gtest/gtest.h"
#include "link/benches/bench.h"

namespace {
/// Acknowledged and best-effort messages cross a clean pair in fragments (packet 20,
/// message 200) and whole (packet 244, message 16).
TEST(Bench, SmallCells) {
  for (const bool ack : {true, false}) {
    EXPECT_TRUE(tpp_bench::RunCell({20, 200, ack}, 200).ok);
    EXPECT_TRUE(tpp_bench::RunCell({244, 16, ack}, 200).ok);
    EXPECT_TRUE(tpp_bench::RunCell({1400, 1024, ack}, 50).ok);
  }
}
}  // namespace
