// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink_receive_test.cc The bad link on the receive side:
 * identity, drop, delay in virtual time, small buffer. @ingroup link_tests */
#include <cstdint>

#include "link/tests/badlink/bad_support.h"

namespace {

using host_test::Bad;
using host_test::Bytes;
using host_test::Guarded;
using host_test::MakeUnit;
using host_test::Source;

constexpr tpp_host_bad_rates kNone = {0, 0, 0, 0, 0};

// Receive once into g; returns the unit (empty when none).
Bytes Take(Bad& b, Guarded& g) {
  std::uint32_t len = 99;
  EXPECT_EQ(
      b.ops.receive(b.ops.user, g.data(), static_cast<std::uint32_t>(g.size()), &len),
      TPP_LINK_OK);
  return g.Copy(len);
}

TEST(BadLinkReceive, AllRatesZeroIsTheIdentity) {
  Source src;
  for (std::uint32_t i = 0; i < 300; i++) {
    src.queue.push_back(MakeUnit(i, 4 + i % 50));
  }
  Bad b(src.Ops(), TPP_HOST_BAD_RECEIVE, 1, kNone, 8, 64);
  b.Init();
  Guarded g(64);
  for (std::uint32_t i = 0; i < 300; i++) {
    ASSERT_EQ(Take(b, g), MakeUnit(i, 4 + i % 50)) << i;
  }
  EXPECT_TRUE(Take(b, g).empty());
  EXPECT_TRUE(g.intact());
  EXPECT_EQ(b.Stats().in, 300U);
  EXPECT_EQ(b.Stats().out, 300U);
}

TEST(BadLinkReceive, DropAllConsumesTheSourceAndDeliversNothing) {
  Source src;
  for (std::uint32_t i = 0; i < 200; i++) {
    src.queue.push_back(MakeUnit(i, 20));
  }
  Bad b(src.Ops(), TPP_HOST_BAD_RECEIVE, 1, {1000, 0, 0, 0, 0}, 4, 64);
  b.Init();
  Guarded g(64);
  for (int i = 0; i < 100; i++) {
    ASSERT_TRUE(Take(b, g).empty());
  }
  EXPECT_TRUE(src.queue.empty());
  EXPECT_EQ(b.Stats().dropped, 200U);
}

TEST(BadLinkReceive, DelayedUnitsAppearOnlyWhenTheirTimeCame) {
  Source src;
  for (std::uint32_t i = 0; i < 3; i++) {
    src.queue.push_back(MakeUnit(i, 12));
  }
  Bad b(src.Ops(), TPP_HOST_BAD_RECEIVE, 1, {0, 0, 0, 1000, 0}, 8, 64);
  b.cfg.delay_min_ms = 10;
  b.cfg.delay_max_ms = 10;
  b.Init();
  Guarded g(64);
  ASSERT_EQ(tpp_host_bad_advance(&b.bad, 5), TPP_LINK_OK);
  EXPECT_TRUE(Take(b, g).empty());  // pulled and stored, due at 15
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 3U);
  EXPECT_EQ(tpp_host_bad_next_deadline(&b.bad), 15U);
  ASSERT_EQ(tpp_host_bad_advance(&b.bad, 14), TPP_LINK_OK);
  EXPECT_TRUE(Take(b, g).empty());
  ASSERT_EQ(tpp_host_bad_advance(&b.bad, 15), TPP_LINK_OK);
  for (std::uint32_t i = 0; i < 3; i++) {
    EXPECT_EQ(Take(b, g), MakeUnit(i, 12));
  }
  EXPECT_TRUE(Take(b, g).empty());
  ASSERT_EQ(tpp_host_bad_advance(&b.bad, 3), TPP_LINK_OK);  // time never goes back
  EXPECT_EQ(b.bad.now_ms, 15U);
}

TEST(BadLinkReceive, ABufferTooSmallKeepsTheUnit) {
  Source src;
  src.queue.push_back(MakeUnit(1, 40));
  Bad b(src.Ops(), TPP_HOST_BAD_RECEIVE, 1, kNone, 4, 64);
  b.Init();
  Guarded small(10), big(64);
  std::uint32_t len = 5;
  EXPECT_EQ(b.ops.receive(b.ops.user, small.data(), 10, &len),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(len, 0U);
  EXPECT_TRUE(small.intact());
  EXPECT_EQ(Take(b, big), MakeUnit(1, 40));
}

TEST(BadLinkReceive, AnInnerUnitAboveUnitMaxIsAnErrorNotAnOverflow) {
  Source src;
  src.queue.push_back(MakeUnit(1, 60));
  Bad b(src.Ops(), TPP_HOST_BAD_RECEIVE, 1, kNone, 4, 32);
  b.Init();
  Guarded g(64);
  std::uint32_t len = 5;
  EXPECT_EQ(b.ops.receive(b.ops.user, g.data(), 64, &len), TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(b.ops.receive(b.ops.user, nullptr, 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
