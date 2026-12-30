// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/receive_test.cc The receive pipeline of spec.md section 3.5
 * on a datagram binding with and without integrity: check order and counters.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hello;
using tpp_test::Rig;
using tpp_test::WithCrc;

// A HELLO of the link of Crc: no RELIABLE.
Bytes H(std::uint32_t mine, std::uint32_t echo, bool e = false) {
  return Hello(mine, echo, e, 0x11, 244, 0);
}

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;
const Bytes kData = {0x12, 0x10, 0x00, 0x20, 0x01};

// A link in state HELLO on a datagram binding that adds a CRC-32 trailer (mtu 24).
struct Crc : Rig {
  Crc() : Rig(tpp_test::kRaw, 24) {
    Up(kMine);
    (void)Take();
  }
};

TEST(Pipeline, EmptyUnitIsEmptyFrameAndNotAPacket) {
  Rig r;
  const std::uint8_t b = 0;
  EXPECT_EQ(tpp_link_receive(r.l(), &b, 0, r.now), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_empty_frame, 1U);
  EXPECT_COUNT(r, packets_in, 0U);
  EXPECT_EQ(tpp_link_receive(r.l(), nullptr, 1, r.now), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Pipeline, FormatIsCheckedBeforeTypeBeforeAnythingElse) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Bytes{0x70}), TPP_LINK_OK);  // format 1 and type 3: BAD_FORMAT only
  EXPECT_EQ(r.Rx(Bytes{0xF0, 0x10}), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Bytes{0x30, 0x00}), TPP_LINK_OK);  // format 0, type 3
  EXPECT_COUNT(r, drop_bad_format, 2U);
  EXPECT_COUNT(r, drop_bad_type, 1U);
  EXPECT_COUNT(r, packets_in, 3U);
  EXPECT_TRUE(r.Take().empty()) << "no stray HELLO for a unit that failed";
}

TEST(Pipeline, OversizeComparesWithMyMaxPacket) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  Bytes h = Hello(kPeer, 0);
  h.resize(244, 0xEE);
  EXPECT_EQ(r.Rx(h), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_oversize, 0U);
  h.push_back(0xEE);
  EXPECT_EQ(r.Rx(h), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_oversize, 1U);
  EXPECT_EQ(r.Rx(Bytes(245, 0x10)), TPP_LINK_OK) << "any type";
  EXPECT_COUNT(r, drop_oversize, 2U);
}

TEST(Pipeline, ParseFailuresAreCountedByReason) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  Bytes h = Hello(kPeer, 0);
  h.pop_back();
  h.pop_back();
  h.pop_back();  // 15 bytes: ends inside the fixed part
  EXPECT_EQ(r.Rx(h), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_truncated, 1U);
  EXPECT_EQ(r.Rx(Bytes{0x14, 0x10, 0x00, 0x20, 0x01}),
            TPP_LINK_OK);  // a reserved flag bit
  EXPECT_COUNT(r, drop_reserved_flag, 1U);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
}

TEST(PipelineCrc, TrailerIsCheckedWithTheNoncePairPrefix) {
  Crc r;
  EXPECT_EQ(r.Rx(WithCrc(H(kPeer, 0), 0, 0)), TPP_LINK_OK);  // a HELLO: all-zero prefix
  EXPECT_COUNT(r, drop_crc, 0U);
  EXPECT_EQ(r.Take(), WithCrc(H(kMine, kPeer), 0, 0));
  Bytes bad = WithCrc(H(kPeer, 0), 0, 0);
  bad.back() ^= 1;
  EXPECT_EQ(r.Rx(bad), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_crc, 1U);
  EXPECT_TRUE(r.Take().empty());
}

TEST(PipelineCrc, AUnitUnderFiveBytesIsACrcDropInEveryState) {
  Rig closed(tpp_test::kRaw, 24);
  for (std::size_t n = 1; n <= 4; ++n) {
    EXPECT_EQ(closed.Rx(Bytes(n, 0x10)), TPP_LINK_OK);
  }
  EXPECT_COUNT(closed, drop_crc, 4U);
  EXPECT_COUNT(closed, drop_not_established, 0U);
  Crc r;
  EXPECT_EQ(r.Rx(Bytes{0x00, 0x11, 0xD4, 0xC3}), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_crc, 1U);
  EXPECT_TRUE(r.Take().empty());
}

TEST(PipelineCrc, FormatAndTypeComeBeforeTheCrc) {
  Crc r;
  EXPECT_EQ(r.Rx(Bytes{0xF0}), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Bytes{0x70, 0x10}), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Bytes{0x30, 0x10, 0x00, 0x00, 0x00, 0x00}), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_bad_format, 2U);
  EXPECT_COUNT(r, drop_bad_type, 1U);
  EXPECT_COUNT(r, drop_crc, 0U);
}

TEST(PipelineCrc, OversizeCountsWithoutTheTrailerAndAfterTheCrc) {
  Crc r;
  Bytes h = H(kPeer, 0);
  h.resize(244, 0xEE);
  EXPECT_EQ(r.Rx(WithCrc(h, 0, 0)),
            TPP_LINK_OK);  // 248 bytes on the wire, 244 without the trailer
  EXPECT_COUNT(r, drop_oversize, 0U);
  h.push_back(0xEE);
  Bytes bad = WithCrc(h, 0, 0);
  bad.back() ^= 1;
  EXPECT_EQ(r.Rx(bad), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_oversize, 0U) << "a bad CRC is not looked at further";
  EXPECT_COUNT(r, drop_crc, 1U);
  EXPECT_EQ(r.Rx(WithCrc(h, 0, 0)), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_oversize, 1U);
}

TEST(PipelineCrc, DataAndAckInHelloAreNotCrcChecked) {
  Crc r;  // the prefix needs the peer nonce, unknown in HELLO: the comparison is skipped,
          // the stray rule runs
  EXPECT_EQ(r.Rx(Bytes{0x12, 0x10, 0x00, 0x20, 0x01, 1, 2, 3, 4}), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_crc, 0U);
  EXPECT_COUNT(r, drop_not_established, 1U);
  EXPECT_EQ(r.Take(), WithCrc(H(kMine, 0), 0, 0));
}

TEST(PipelineCrc, SentDataUsesMyNonceThenThePeers) {
  Crc r;  // CLOSE is the only DATA packet this module makes: its CRC prefix is my nonce,
          // then the peer's
  EXPECT_EQ(r.Rx(WithCrc(H(kPeer, kMine), 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_EQ(r.Take(), WithCrc(H(kMine, kPeer, true), 0, 0));
  while (!r.Take().empty()) {}
  EXPECT_EQ(tpp_link_close(r.l(), 3, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), WithCrc(Bytes{0x10, 0x02, 0x00, 0x03}, kMine, kPeer));
}

}  // namespace
