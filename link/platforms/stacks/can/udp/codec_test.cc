// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/codec_test.cc The datagram of the UDP CAN port
 * (test only): the bytes of the example of the design note, every format round trip, and
 * every rule that drops a datagram without a word. @ingroup link_stacks */
#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "link/platforms/stacks/can/udp/udp.h"

namespace {

using Bytes = std::vector<std::uint8_t>;

/// A CAN frame with this identifier, flags and data.
tpp_can_frame Frame(std::uint32_t id, std::uint8_t flags, Bytes data) {
  tpp_can_frame f = {};
  f.id = id;
  f.flags = flags;
  f.len = static_cast<std::uint8_t>(data.size());
  std::copy(data.begin(), data.end(), f.data);
  return f;
}

/// Decodes a byte vector.
int Dec(const Bytes& b, tpp_can_frame* f) {
  return tpp_can_udp_decode(b.data(), static_cast<std::uint32_t>(b.size()), f);
}

// The example of the design note: the frame 0x123, classic, data 01 02 is 00 00 01 23 00
// 02 01 02.
TEST(CanUdpCodec, TheExampleOfTheNote) {
  std::uint8_t d[TPP_CAN_UDP_MAX];
  ASSERT_EQ(tpp_can_udp_encode(&(const tpp_can_frame&)Frame(0x123, 0, {1, 2}), d), 8u);
  EXPECT_EQ(Bytes(d, d + 8), (Bytes{0, 0, 1, 0x23, 0, 2, 1, 2}));
  tpp_can_frame f;
  ASSERT_EQ(tpp_can_udp_decode(d, 8, &f), 1);
  EXPECT_EQ(f.id, 0x123u);
  EXPECT_EQ(f.len, 2u);
}

TEST(CanUdpCodec, EveryFormatRoundTrips) {
  std::uint8_t d[TPP_CAN_UDP_MAX];
  for (std::uint32_t len : {0u, 1u, 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u}) {
    for (const int flags : {0, 1, 2, 3, 6, 7}) {
      const bool fd = (flags & 2) != 0;
      tpp_can_frame f = Frame((flags & 1) ? 0x1FFFFFFFu : 0x7FFu,
                              static_cast<std::uint8_t>(flags), Bytes(len, 0x5A));
      const std::uint32_t n = tpp_can_udp_encode(&f, d);
      if (len > 8 && !fd) {
        EXPECT_EQ(n, 0u) << "len " << len << " flags " << flags;
        continue;
      }
      ASSERT_EQ(n, 6 + len);
      tpp_can_frame g;
      ASSERT_EQ(tpp_can_udp_decode(d, n, &g), 1);
      const auto* sent = reinterpret_cast<const std::uint8_t*>(&f);
      EXPECT_TRUE(
          std::equal(sent, sent + sizeof f, reinterpret_cast<const std::uint8_t*>(&g)));
    }
  }
}

// What a receiver drops, without a word.
TEST(CanUdpCodec, WhatIsDropped) {
  tpp_can_frame f;
  const Bytes ok = {0, 0, 1, 0x23, 0, 2, 1, 2};
  ASSERT_EQ(Dec(ok, &f), 1);
  EXPECT_EQ(tpp_can_udp_decode(ok.data(), 5u, &f), 0) << "shorter than 6";
  EXPECT_EQ(tpp_can_udp_decode(ok.data(), 7u, &f), 0) << "shorter than 6 + n";
  Bytes longer = ok;
  longer.push_back(9);
  EXPECT_EQ(Dec(longer, &f), 0) << "longer than 6 + n";
  for (const int flags : {8, 16, 32, 64, 128, 4, 5}) {  // a reserved bit; BRS without FD
    Bytes b = ok;
    b[4] = static_cast<std::uint8_t>(flags);
    EXPECT_EQ(Dec(b, &f), 0) << int(flags);
  }
  Bytes big = {0, 0, 8, 0, 0, 0};  // 0x800 without EXT
  EXPECT_EQ(Dec(big, &f), 0);
  big = {0x20, 0, 0, 0, 1, 0};  // above 0x1FFFFFFF with EXT
  EXPECT_EQ(Dec(big, &f), 0);
  big = {0x1F, 0xFF, 0xFF, 0xFF, 1, 0};
  EXPECT_EQ(Dec(big, &f), 1);
  const Bytes nine = {0, 0, 0, 1, 0, 9, 1, 2, 3, 4, 5, 6, 7, 8, 9};  // 9 bytes without FD
  EXPECT_EQ(Dec(nine, &f), 0);
  Bytes ten = {0, 0, 0, 1, 2, 10};
  ten.resize(16, 0);  // 10 bytes with FD: not in the list
  EXPECT_EQ(Dec(ten, &f), 0);
}

}  // namespace
