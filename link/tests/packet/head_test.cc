// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/head_test.cc The message header (spec.md section 7.1): every
 * kind, its limits, and every malformed form. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

// Parses a header on an exact-size copy of in; rc is the return code.
tpp_link_msg_head ParseHead(std::uint32_t kind, const Bytes& in, std::int32_t* rc) {
  const Bytes copy(in);  // NOLINT(performance-unnecessary-copy-initialization): its end
                         // is the end of the block, for ASan
  tpp_link_msg_head h;
  std::memset(&h, 0xFF, sizeof h);
  *rc = tpp_link_pkt_head(kind, copy.data(), static_cast<std::uint32_t>(copy.size()), &h);
  return h;
}

// True when every proper prefix of the header (and the empty input) is refused.
bool CutsAreRefused(std::uint32_t kind, const Bytes& header) {
  for (std::size_t len = 0; len < header.size(); ++len) {
    std::int32_t rc = 0;
    ParseHead(kind,
              Bytes(header.begin(), header.begin() + static_cast<std::ptrdiff_t>(len)),
              &rc);
    if (rc != TPP_LINK_E_INVALID_ARGUMENT) {
      return false;
    }
  }
  return true;
}

TEST(MsgHead, PublishId) {
  std::int32_t rc = 0;
  tpp_link_msg_head h = ParseHead(TPP_LINK_KIND_PUBLISH, Hex("20 08 CC"),
                                  &rc);  // the payload follows the header
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.kind, TPP_LINK_KIND_PUBLISH);
  EXPECT_EQ(h.id, 32);
  EXPECT_EQ(h.size, 1);
  h = ParseHead(TPP_LINK_KIND_PUBLISH, Hex("80 01"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.id, 128);
  EXPECT_EQ(h.size, 2);
  h = ParseHead(TPP_LINK_KIND_PUBLISH, Hex("FF 7F"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.id, 16383);
  h = ParseHead(TPP_LINK_KIND_PUBLISH, Hex("01"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.id, 1);
}

TEST(MsgHead, PublishErrors) {
  std::int32_t rc = 0;
  ParseHead(TPP_LINK_KIND_PUBLISH, Hex("00"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // id 0
  ParseHead(TPP_LINK_KIND_PUBLISH, Hex("80 00"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // not minimal
  ParseHead(TPP_LINK_KIND_PUBLISH, Hex("80 80 01"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // 3 bytes: above 16383
  ParseHead(TPP_LINK_KIND_PUBLISH, Hex("80"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // cut off
  EXPECT_TRUE(CutsAreRefused(TPP_LINK_KIND_PUBLISH, Hex("FF 7F")));
}

TEST(MsgHead, RequestOfX2) {
  std::int32_t rc = 0;
  const tpp_link_msg_head h =
      ParseHead(TPP_LINK_KIND_REQUEST, Hex("21 01 00 88 27 08 D0 0F"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.id, 33);
  EXPECT_EQ(h.call_id, 1);
  EXPECT_EQ(h.deadline_ms, 5000u);
  EXPECT_EQ(h.size, 5);
}

TEST(MsgHead, RequestLimits) {
  std::int32_t rc = 0;
  tpp_link_msg_head h = ParseHead(TPP_LINK_KIND_REQUEST, Hex("20 FF FF FF FF 7F"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.call_id, 65535);
  EXPECT_EQ(h.deadline_ms, 2097151u);
  EXPECT_EQ(h.size, 6);
  h = ParseHead(TPP_LINK_KIND_REQUEST, Hex("20 01 00 01"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.deadline_ms, 1u);
  EXPECT_EQ(h.size, 4);
}

TEST(MsgHead, RequestErrors) {
  const char* const bad[] = {"00 01 00 01",           // id 0
                             "20 00 00 01",           // call_id 0
                             "20 01 00 00",           // deadline 0
                             "20 01 00 80 00",        // deadline not minimal
                             "20 01 00 80 80 80 01",  // deadline of 4 bytes
                             "20 01 00 80 80"};       // deadline cut off
  for (const char* hex : bad) {
    std::int32_t rc = 0;
    ParseHead(TPP_LINK_KIND_REQUEST, Hex(hex), &rc);
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  }
  EXPECT_TRUE(CutsAreRefused(TPP_LINK_KIND_REQUEST, Hex("A0 01 01 00 88 27")));
}

TEST(MsgHead, Reply) {
  std::int32_t rc = 0;
  tpp_link_msg_head h = ParseHead(TPP_LINK_KIND_REPLY, Hex("01 00 00 08 D0 0F"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.call_id, 1);
  EXPECT_EQ(h.status, 0);
  EXPECT_EQ(h.size, 3);
  for (std::uint32_t status :
       {1u, 16u, 17u,
        255u}) {  // 17..255 are reserved: reported by the layer above, not an error here
    h = ParseHead(TPP_LINK_KIND_REPLY,
                  Bytes{0x02, 0x00, static_cast<std::uint8_t>(status)}, &rc);
    ASSERT_EQ(rc, TPP_LINK_OK);
    EXPECT_EQ(h.status, status);
  }
  ParseHead(TPP_LINK_KIND_REPLY, Hex("00 00 00"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // call_id 0
  EXPECT_TRUE(CutsAreRefused(TPP_LINK_KIND_REPLY, Hex("01 00 00")));
}

TEST(MsgHead, Cancel) {
  std::int32_t rc = 0;
  const tpp_link_msg_head h = ParseHead(TPP_LINK_KIND_CANCEL, Hex("05 00"), &rc);
  ASSERT_EQ(rc, TPP_LINK_OK);
  EXPECT_EQ(h.call_id, 5);
  EXPECT_EQ(h.size, 2);
  ParseHead(TPP_LINK_KIND_CANCEL, Hex("05 00 AA"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // CANCEL has no payload
  ParseHead(TPP_LINK_KIND_CANCEL, Hex("00 00"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(CutsAreRefused(TPP_LINK_KIND_CANCEL, Hex("05 00")));
}

// The five kinds of streaming (spec.md sections 7.1 and 7.7), parsed only in a build with
// streaming; without it they are unknown kinds (the next test).
TEST(MsgHead, StreamingKinds) {
  if (TPP_LINK_STREAMING == 0) {
    GTEST_SKIP() << "built with TPP_LINK_STREAMING=0";
  }
  std::int32_t rc = 0;
  for (std::uint32_t kind :
       {TPP_LINK_KIND_ITEM, TPP_LINK_KIND_RITEM}) {  // call_id, then the payload
    const tpp_link_msg_head h = ParseHead(kind, Hex("05 00 AA BB"), &rc);
    ASSERT_EQ(rc, TPP_LINK_OK);
    EXPECT_EQ(h.call_id, 5);
    EXPECT_EQ(h.size, 2);
    EXPECT_EQ(h.limit, 0);
    ParseHead(kind, Hex("00 00 AA"), &rc);
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // call_id 0
    EXPECT_TRUE(CutsAreRefused(kind, Hex("05 00")));
  }
  ParseHead(TPP_LINK_KIND_END, Hex("05 00"), &rc);
  EXPECT_EQ(rc, TPP_LINK_OK);
  ParseHead(TPP_LINK_KIND_END, Hex("05 00 AA"), &rc);
  EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // an END has no payload
  for (std::uint32_t kind :
       {TPP_LINK_KIND_GRANT, TPP_LINK_KIND_RGRANT}) {  // call_id and limit
    const tpp_link_msg_head h = ParseHead(kind, Hex("05 00 FE"), &rc);
    ASSERT_EQ(rc, TPP_LINK_OK);
    EXPECT_EQ(h.call_id, 5);
    EXPECT_EQ(h.size, 3);
    EXPECT_EQ(h.limit, 0xFE);
    ParseHead(kind, Hex("05 00 FE AA"), &rc);
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);  // a grant has no payload
    EXPECT_TRUE(CutsAreRefused(kind, Hex("05 00 FE")));
  }
}

TEST(MsgHead, UnknownKindsAreUnsupportedNotMalformed) {
  for (std::uint32_t kind = TPP_LINK_STREAMING != 0 ? 9 : 4; kind < 40; ++kind) {
    std::int32_t rc = 0;
    ParseHead(kind, Hex("20 01 00 01"), &rc);
    EXPECT_EQ(rc, TPP_LINK_E_UNSUPPORTED);
  }
}

TEST(MsgHead, BadArguments) {
  tpp_link_msg_head h;
  const Bytes b = Hex("20");
  EXPECT_EQ(tpp_link_pkt_head(TPP_LINK_KIND_PUBLISH, b.data(), 1, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_head(TPP_LINK_KIND_PUBLISH, nullptr, 1, &h),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_head(TPP_LINK_KIND_PUBLISH, nullptr, 0, &h),
            TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
