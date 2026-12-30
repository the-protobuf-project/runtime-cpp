// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/packet/build_test.cc The builders: fields with no wire form are refused, nothing is written past cap, and *len is the size needed. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

// Builds with every cap from 0 to size + 2: short ones return BUFFER_TOO_SMALL with the full size in *len, and none writes
// outside its buffer.
template <typename Fn> void EveryCap(const Bytes& want, Fn build) {
  for (std::size_t cap = 0; cap <= want.size() + 2; ++cap) {
    Guarded g(cap);
    std::uint32_t len = 0;
    const std::int32_t rc = build(g.data(), static_cast<std::uint32_t>(cap), &len);
    EXPECT_TRUE(g.Intact());
    EXPECT_EQ(len, want.size());
    if (cap < want.size()) {
      EXPECT_EQ(rc, TPP_LINK_E_BUFFER_TOO_SMALL);
    } else {
      EXPECT_EQ(rc, TPP_LINK_OK);
      EXPECT_EQ(g.Contents(len), want);
    }
  }
}

TEST(Build, HelloAtEveryCap) {
  const tpp_link_pkt p = HelloA();
  EveryCap(Hex("00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00"),
           [&](std::uint8_t* out, std::uint32_t cap, std::uint32_t* len) { return tpp_link_pkt_put_hello(&p, out, cap, len); });
}

TEST(Build, DataAtEveryCap) {
  const Bytes payload = Hex("08 D0 0F");
  const tpp_link_pkt p = Data(TPP_LINK_PF_ACKREQ, 2, 1, 0, payload);
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_REQUEST, 33, 1, 5000, 0);
  EveryCap(Hex("12 21 00 21 01 00 88 27 08 D0 0F"),
           [&](std::uint8_t* out, std::uint32_t cap, std::uint32_t* len) { return tpp_link_pkt_put_data(&p, &h, out, cap, len); });
}

TEST(Build, AckAtEveryCap) {
  tpp_link_pkt p = {};
  p.flags = TPP_LINK_PF_PROGRESS;
  p.channel = 3;
  p.offset = 300;
  EveryCap(Hex("21 30 00 AC 02"), [&](std::uint8_t* out, std::uint32_t cap, std::uint32_t* len) { return tpp_link_pkt_put_ack(&p, out, cap, len); });
}

TEST(Build, HelloFieldsOutsideSection34AreRefused) {
  std::int32_t rc = 0;
  for (int field = 0; field < 7; ++field) {
    tpp_link_pkt p = HelloA();
    if (field == 0) {
      p.versions = 0x00;
    }
    if (field == 1) {
      p.versions = 0x12;
    }
    if (field == 2) {
      p.my_nonce = 0;
    }
    if (field == 3) {
      p.max_packet = 19;
    }
    if (field == 4) {
      p.max_message = 0;
    }
    if (field == 5) {
      p.frag_window = 0;
    }
    if (field == 6) {
      p.names_count = 12257;
    }
    EXPECT_TRUE(BuildHello(p, &rc).empty());
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  }
}

// Spec 3.4: bit 0 RELIABLE; bit 1 SECURE, 1 when the side is required (a build without security is an off side: 0); bits 3-2 reserved, sent as 0;
// bits 7-4 the stream window (0 in a build without streaming). The builder sends what it is given inside that set; which link sets SECURE is
// tests/security/hello_caps_test.cc.
TEST(Build, HelloSendsReservedBitsAsZero) {
  tpp_link_pkt p = HelloA();
  p.flags = 0x0F;
  p.capabilities = 0xFF;
  const Bytes out = BuildHello(p);
  EXPECT_EQ(out[0], 0x01);  // only E
  EXPECT_EQ(out[15], (TPP_LINK_STREAMING ? 0xF0 : 0x00) | 0x01 | (TPP_LINK_SECURITY ? 0x02 : 0x00));
  EXPECT_EQ(out[15] & 0x0C, 0);  // bits 3-2, in every build
  p.capabilities = 0xFD;         // SECURE not asked for: the builder does not add it
  EXPECT_EQ(BuildHello(p)[15], TPP_LINK_STREAMING ? 0xF1 : 0x01);
}

TEST(Build, DataFieldsWithNoWireFormAreRefused) {
  const Bytes payload = Hex("AA");
  const tpp_link_msg_head pub = Head(TPP_LINK_KIND_PUBLISH, 32, 0, 0, 0);
  std::int32_t rc = 0;
  const auto refused = [&](tpp_link_pkt p, const tpp_link_msg_head* h) {
    EXPECT_TRUE(BuildData(p, h, &rc).empty());
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  };
  tpp_link_pkt p = Data(0, 1, 0, 0, payload);
  EXPECT_FALSE(BuildData(p, &pub).empty());
  p.flags = 4;
  refused(p, &pub);  // a reserved flag
  p = Data(0, 16, 0, 0, payload);
  refused(p, &pub);  // channel above 15
  p = Data(0, 1, 16, 0, payload);
  refused(p, &pub);  // kind above 15
  p = Data(0, 1, 1, 0, payload);
  refused(p, &pub);  // the header is not that of the kind
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, payload);
  p.offset = 65535;
  p.total_len = 9;
  refused(p, nullptr);
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, Bytes());
  p.offset = 5;
  refused(p, nullptr);  // a fragment carries a byte
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, payload);
  p.offset = 0;
  p.total_len = 0;
  refused(p, &pub);
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, payload);
  p.offset = 0;
  p.total_len = 65536;
  refused(p, &pub);
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, Hex("AA BB"));
  p.offset = 0;
  p.total_len = 1;
  refused(p, &pub);  // more than total_len
  p = Data(TPP_LINK_PF_FRAG, 1, 0, 0, payload);
  p.offset = 5;
  refused(p, &pub);  // a continuation has no header
  p = Data(0, 1, 0, 0, payload);
  p.body_len = 65536;
  refused(p, &pub);
  p = Data(0, 1, 0, 0, payload);
  p.body = nullptr;
  refused(p, &pub);
}

TEST(Build, MessageHeadersWithNoWireFormAreRefused) {
  const Bytes payload = Hex("AA");
  const tpp_link_msg_head bad[] = {Head(TPP_LINK_KIND_PUBLISH, 0, 0, 0, 0),       Head(TPP_LINK_KIND_PUBLISH, 16384, 0, 0, 0),
                                   Head(TPP_LINK_KIND_REQUEST, 1, 0, 5, 0),       Head(TPP_LINK_KIND_REQUEST, 1, 1, 0, 0),
                                   Head(TPP_LINK_KIND_REQUEST, 1, 1, 2097152, 0), Head(TPP_LINK_KIND_REQUEST, 0, 1, 5, 0),
                                   Head(TPP_LINK_KIND_REPLY, 0, 0, 0, 0),         Head(TPP_LINK_KIND_CANCEL, 0, 0, 0, 0)};
  for (const tpp_link_msg_head& h : bad) {
    std::int32_t rc = 0;
    EXPECT_TRUE(BuildData(Data(TPP_LINK_PF_ACKREQ, 1, h.kind, 0, payload), &h, &rc).empty());
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  }
  const tpp_link_msg_head last = Head(TPP_LINK_KIND_REQUEST, 16383, 65535, 2097151, 0);
  std::int32_t rc = 0;
  EXPECT_EQ(BuildData(Data(TPP_LINK_PF_ACKREQ, 1, 1, 0, payload), &last, &rc), Hex("12 11 00 FF 7F FF FF FF FF 7F AA"));
  EXPECT_EQ(rc, TPP_LINK_OK);
}

TEST(Build, AckFieldsWithNoWireFormAreRefused) {
  std::int32_t rc = 0;
  tpp_link_pkt p = {};
  const auto refused = [&]() {
    EXPECT_TRUE(BuildAck(p, &rc).empty());
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT);
  };
  for (std::uint8_t s = 9; s <= 15; ++s) {
    p = {};
    p.status = s;
    refused();
  }  // 9..15 are never sent (spec 3.3)
  p = {};
  p.status = 8;  // 8 AUTH is the answer to a SECURE message: built only with security
  if (TPP_LINK_SECURITY) {
    EXPECT_EQ(BuildAck(p), Hex("20 08 00"));
  } else {
    refused();
  }
  p = {};
  p.status = 8;
  p.flags = TPP_LINK_PF_PROGRESS;
  p.offset = 5;
  refused();  // a progress ACK has status 0, in every build
  p = {};
  p.status = 16;
  refused();  // not a nibble
  p = {};
  p.channel = 16;
  refused();
  p = {};
  p.flags = 2;
  refused();  // a reserved flag
  p = {};
  p.flags = TPP_LINK_PF_PROGRESS;
  refused();  // offset 0
  p = {};
  p.flags = TPP_LINK_PF_PROGRESS;
  p.offset = 65535;
  refused();
  p = {};
  p.flags = TPP_LINK_PF_PROGRESS;
  p.offset = 5;
  p.status = 1;
  refused();
  p = {};
  p.status = 7;
  p.channel = 15;
  p.seq = 255;
  EXPECT_EQ(BuildAck(p), Hex("20 F7 FF"));
}

TEST(Build, BadArguments) {
  std::uint8_t buf[32];
  std::uint32_t len = 0;
  const tpp_link_pkt p = HelloA();
  EXPECT_EQ(tpp_link_pkt_put_hello(nullptr, buf, 32, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_put_hello(&p, nullptr, 32, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_put_hello(&p, buf, 32, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_put_data(nullptr, nullptr, buf, 32, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_put_ack(nullptr, buf, 32, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_put_hello(&p, nullptr, 0, &len), TPP_LINK_E_BUFFER_TOO_SMALL);  // cap 0 and no buffer: the size only
  EXPECT_EQ(len, 18u);
}

}  // namespace
