// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/soak_test.cc The soak as a test: 3 seeds of the mild profile
 * with 2,000 messages each; every check must hold. @ingroup link_tests */
#include "gtest/gtest.h"
#include "link/tests/soak/sim.h"

namespace {
/// Runs seed s of the mild profile.
tpp_soak::Report Mild(std::uint64_t s) {
  tpp_soak::Options o;
  o.seed = s;
  o.profile = tpp_soak::FindProfile("mild");
  o.messages = 2000;
  return tpp_soak::RunSeed(o);
}

/// Seeds 1..3 of the mild profile pass all checks.
TEST(Soak, MildSeeds) {
  tpp_soak::PrintHeader();
  for (std::uint64_t s = 1; s <= 3; ++s) {
    const tpp_soak::Report r = Mild(s);
    tpp_soak::PrintRow(r);
    EXPECT_TRUE(r.ok) << "seed " << s << ": " << r.fail;
    EXPECT_EQ(r.step_errors, 0U) << "seed " << s;
  }
}
}  // namespace
