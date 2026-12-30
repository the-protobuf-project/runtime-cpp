// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/parse_test.cc Parse of valid packets in their odd forms; the
 * fragment room is in room_test.cc. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

TEST(Parse, WholeMessageWithNoPayload) {
  const Parsed r = Parse(Hex("10 10 07 20"));
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.body, Hex("20"));  // the header only; the payload is empty
  EXPECT_EQ(r.pkt.offset, 0u);
  EXPECT_EQ(r.pkt.total_len, 0u);
}

TEST(Parse, Channel0HasNoMessageHeaderAndKeepsTheOpcode) {
  const Parsed r = Parse(Hex("12 01 09 01 02 03"));  // PING with 3 bytes
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.channel, 0);
  EXPECT_EQ(r.pkt.kind, TPP_LINK_OP_PING);
  EXPECT_EQ(r.body, Hex("01 02 03"));
}

TEST(Parse, DataWithNoBodyAtAll) {
  const Parsed r = Parse(Hex("10 00 00"));
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.body_len, 0u);
}

TEST(Parse, FragmentThatIsCompleteInOnePacketIsAccepted) {
  const Parsed r =
      Parse(Hex("13 30 00 00 03 23 AA BB AC"));  // total_len 3 and 3 payload bytes after
                                                 // the id: the caller decides
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.offset, 0u);
  EXPECT_EQ(r.pkt.total_len, 3u);
  EXPECT_EQ(r.body, Hex("23 AA BB AC"));
}

TEST(Parse, OffsetsAndTotalsAtTheirLimits) {
  Parsed r = Parse(Hex("11 10 00 FE FF 03 AA"));  // offset 65534
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.offset, 65534u);
  r = Parse(Hex("11 10 00 00 FF FF 03 20 AA"));  // total_len 65535
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.total_len, 65535u);
  r = Parse(Hex("11 10 00 00 01 20"));  // total_len 1
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  r = Parse(Hex("21 10 00 FE FF 03"));  // progress offset 65534
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.offset, 65534u);
}

TEST(Parse, AckIgnoresBytesAfterItsEnd) {
  Parsed r = Parse(Hex("20 20 00 DE AD"));
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.seq, 0);
  r = Parse(Hex("21 20 00 0E DE AD"));
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.offset, 14u);
}

TEST(Parse, HelloOddButValidFormsAreAccepted) {
  const char* const odd[] = {
      "06 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00",  // flag bits 3-1 set
      "00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 FF 03 00",  // capability bits 7-1 set
      "00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00 DE AD",  // longer than 18
                                                                      // bytes
      "00 21 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00",        // versions 1 to 2
      "00 FF D4 C3 B2 A1 00 00 00 00 14 00 01 00 01 00 E0 2F",  // 15..15, packet 20,
                                                                // message 1, window 1,
                                                                // names 12256
  };
  for (const char* hex : odd) {
    const Parsed r = Parse(Hex(hex));
    EXPECT_EQ(r.rc, TPP_LINK_OK);
  }
  EXPECT_EQ(Parse(Hex(odd[0])).pkt.flags,
            0);  // bits 3-1 are dropped from the view; E is bit 0
  EXPECT_EQ(Parse(Hex(odd[1])).pkt.capabilities, 0xFF);
  EXPECT_EQ(Parse(Hex(odd[4])).pkt.names_count, 12256);
}

TEST(Parse, ClearsTheOutputFirst) {
  tpp_link_pkt p;
  std::memset(&p, 0xFF, sizeof p);
  const Bytes bad = Hex("10 10");
  EXPECT_EQ(tpp_link_pkt_parse(bad.data(), 2, &p), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(p.drop, TPP_LINK_C_TRUNCATED);
  EXPECT_EQ(p.my_nonce, 0u);
  EXPECT_EQ(p.body, nullptr);
  EXPECT_EQ(p.channel, 0);
}

TEST(Parse, BadArguments) {
  tpp_link_pkt p;
  const Bytes ok = Hex("20 00 00");
  EXPECT_EQ(tpp_link_pkt_parse(ok.data(), 3, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_parse(nullptr, 3, &p), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_parse(nullptr, 0, &p),
            TPP_LINK_E_INVALID_ARGUMENT);  // a drop (TRUNCATED), not a crash
  EXPECT_EQ(p.drop, TPP_LINK_C_TRUNCATED);
}

}  // namespace
