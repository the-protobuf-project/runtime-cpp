// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/clock_test.cc The 100 ms rule of the extra 00 before a stream
 * frame (spec.md section 4.4) compares the time the last frame was taken with the clock
 * by its age: a frame taken 2^31 ms (24.9 days) or more ago counts as long past, so the
 * next frame has its extra 00 after 25, 50 and 75 days of silence. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Frame;
using tpp_test::Hello;
using tpp_test::Rig;
using tpp_test::WithCrc;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;
constexpr std::uint64_t kDay = 86400000ULL;
// 2^32 ms and 50 ms: the 32-bit age of the stored time wraps to 50 ms, which is under the
// limit of 100 ms.
constexpr std::uint64_t kWrapped = 4294967296ULL + 50ULL;

/// A test of how long the line was silent (the parameter, in ms).
class Silence : public ::testing::TestWithParam<std::uint64_t> {};

TEST_P(Silence, TheNextFrameHasItsExtraZero) {
  TPP_SKIP_WITHOUT_STREAM();
  Rig r(tpp_test::kStream, 24);
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, 0), 0, 0), true))
      << "the first frame after up";
  r.now += GetParam();
  ASSERT_EQ(r.Rx(Frame(WithCrc(Hello(kPeer, 0), 0, 0))),
            TPP_LINK_OK);  // a HELLO that does not echo my nonce: answered with a HELLO
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0), true))
      << GetParam() << " ms after the last frame";
  r.now += 99;
  ASSERT_EQ(r.Rx(Frame(WithCrc(Hello(kPeer, 0), 0, 0))), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0)))
      << "99 ms after the last frame: no extra 00";
}

// NOLINTNEXTLINE(misc-const-correctness): a variable inside the macro
INSTANTIATE_TEST_SUITE_P(Ms, Silence,
                         ::testing::Values(25 * kDay, 50 * kDay, 75 * kDay, kWrapped));

}  // namespace
