// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink_stream_test.cc Streams over the bad link: three
 * shapes of streaming call, in rounds of one call of each shape at once, over a link that
 * drops, repeats, reorders, delays and corrupts units (the profiles of stream_rig.hpp),
 * with the windows 1, 4 and 15, units of 24 to 128 bytes. At least 10,000 items in each
 * direction, every one exactly once and in order within its call, or its call ends with a
 * status that stream_sim_impl.hpp accepts by name (Unavailable, DeadlineExceeded,
 * ResourceExhausted: the peer stayed BUSY); no call stays open. @ingroup link_tests */
#include <cstdio>

#include "gtest/gtest.h"
#include "link/tests/badlink/stream_sim.hpp"
#include "link/tests/support/features.h"

namespace {

using namespace badstream;

constexpr std::uint64_t kTarget = 10000;  // items in each direction

// One run; prints a row, so that a failure can be repeated: the seed, the profile and the
// window are all there is to it.
template <Limits L>
void Check(const Profile& p, std::uint64_t seed, std::uint32_t mtu,
           std::uint32_t window) {
  Sim<L> sim(p, seed, mtu);
  ASSERT_TRUE(sim.ok());
  const bool ok = sim.Run(kTarget, 400);
  const tpp_host_bad_counters b = sim.Bad();
  const Tally& t = sim.tally;
  std::printf(
      "%-13s seed %2llu W %2u mtu %3u: %llu request and %llu reply items, %u calls (%u "
      "ok, %u unavailable, %u deadline or busy), %u lost %u opened, "
      "bad link: %llu units, %llu dropped %llu repeated %llu reordered %llu delayed %llu "
      "corrupted, %llu s virtual\n",
      p.name, static_cast<unsigned long long>(seed), window, mtu,
      static_cast<unsigned long long>(t.req_items),
      static_cast<unsigned long long>(t.rep_items), t.calls, t.ok, t.unavailable,
      t.deadline, t.lost, t.opened, static_cast<unsigned long long>(b.in),
      static_cast<unsigned long long>(b.dropped),
      static_cast<unsigned long long>(b.repeated),
      static_cast<unsigned long long>(b.reordered),
      static_cast<unsigned long long>(b.delayed),
      static_cast<unsigned long long>(b.corrupted),
      static_cast<unsigned long long>(t.vtime_ms / 1000));
  EXPECT_TRUE(ok) << t.fail;
  EXPECT_GE(t.req_items, kTarget);
  EXPECT_GE(t.rep_items, kTarget);
  EXPECT_EQ(t.ok + t.unavailable + t.deadline, t.calls)
      << "a call ended with a status that is not counted";
}

TEST(BadLinkStream, MildLink) {
  TPP_SKIP_WITHOUT_STREAMING();
  Check<kLimits<4>>(kMild, 1, 24, 4);
  Check<kLimits<4>>(kMild, 2, 64, 4);
  Check<kLimits<1>>(kMild, 3, 128, 1);
  Check<kLimits<15>>(kMild, 4, 40, 15);
}

TEST(BadLinkStream, HarshLink) {
  TPP_SKIP_WITHOUT_STREAMING();
  Check<kLimits<4>>(kHarsh, 5, 64, 4);
  Check<kLimits<15>>(kHarsh, 6, 24, 15);
}

TEST(BadLinkStream, ReorderHeavyLink) {
  TPP_SKIP_WITHOUT_STREAMING();
  Check<kLimits<4>>(kReorder, 7, 40, 4);
  Check<kLimits<2>>(kReorder, 8, 128, 2);
}

}  // namespace
