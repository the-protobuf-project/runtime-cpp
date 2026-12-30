// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/clock_test.cc A stored time (the time the last HELLO was taken)
 * is compared with the clock by its age: one 2^31 ms (24.9 days) or more old counts as
 * long past, not as in the future (spec.md sections 8.2 and 1). An OPEN session that sat
 * idle for 25, 50 or 75 days still answers a restarted peer. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

constexpr std::uint64_t kDay = 86400000ULL;
// 2^32 ms and 50 ms: the 32-bit age of the stored time wraps to 50 ms, which is under the
// limit of 100 ms.
constexpr std::uint64_t kWrapped = 4294967296ULL + 50ULL;

// A HELLO of a peer that restarted: a new nonce, no echo.
const char* const kRestartedPeerHello = "0011EFBEADDE00000000F400000104010300";

/// A test of how long the session was idle (the parameter, in ms).
class Idle : public ::testing::TestWithParam<std::uint64_t> {};

TEST_P(Idle, ARestartedPeerIsAnsweredWithAHello) {
  CallRig r;
  r.Open();  // the last HELLO of this side was taken at 1000
  r.At(r.now + GetParam());
  ASSERT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN))
      << "an idle session has no timer";
  EXPECT_EQ(r.Rx(kRestartedPeerHello),
            TPP_LINK_OK);  // step 2(b): not echoing my nonce, so no reset; the HELLO
                           // limit allows one now
  const std::string tx = r.Tx();
  ASSERT_NE(tx, "-") << "the HELLO was never taken within 100 ms, it was taken "
                     << GetParam() << " ms ago";
  EXPECT_EQ(tx.rfind("0111", 0), 0U) << tx;
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

TEST_P(Idle, TheLimitOfOneHelloPer100MsStillHolds) {
  CallRig r;
  r.Open();
  r.At(r.now + GetParam());
  EXPECT_EQ(r.Rx(kRestartedPeerHello), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  r.At(r.now + 99);
  EXPECT_EQ(r.Rx(kRestartedPeerHello), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "-") << "99 ms after the HELLO taken";
  r.At(r.now + 1);
  EXPECT_EQ(r.Rx(kRestartedPeerHello), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-") << "exactly 100 ms after it";
}

// NOLINTNEXTLINE(misc-const-correctness): a variable inside the macro
INSTANTIATE_TEST_SUITE_P(Ms, Idle,
                         ::testing::Values(25 * kDay, 50 * kDay, 75 * kDay, kWrapped));

}  // namespace
}  // namespace tpp_test
