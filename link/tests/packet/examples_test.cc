// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/examples_test.cc The worked examples X1 to X5 and X7 of
 * spec.md section 16: every packet parses to its fields and is built again byte for byte.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/packet/pkt.h"
#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

namespace {

using namespace tpp_test;

// One DATA example: the packet, its fixed fields, the message header (null: none) and the
// payload after it.
void CheckData(const char* hex, std::uint8_t flags, std::uint8_t channel,
               std::uint8_t kind, std::uint8_t seq, std::uint32_t offset,
               std::uint32_t total_len, const tpp_link_msg_head* head,
               const char* payload) {
  const Bytes packet = Hex(hex);
  const Parsed r = Parse(packet);
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.type, TPP_LINK_PT_DATA);
  EXPECT_EQ(r.pkt.flags, flags);
  EXPECT_EQ(r.pkt.channel, channel);
  EXPECT_EQ(r.pkt.kind, kind);
  EXPECT_EQ(r.pkt.seq, seq);
  EXPECT_EQ(r.pkt.offset, offset);
  EXPECT_EQ(r.pkt.total_len, total_len);
  Bytes body = r.body;
  if (head != nullptr) {
    tpp_link_msg_head got = {};
    ASSERT_EQ(tpp_link_pkt_head(kind, body.data(),
                                static_cast<std::uint32_t>(body.size()), &got),
              TPP_LINK_OK);
    EXPECT_EQ(got.kind, head->kind);
    EXPECT_EQ(got.id, head->id);
    EXPECT_EQ(got.call_id, head->call_id);
    EXPECT_EQ(got.deadline_ms, head->deadline_ms);
    EXPECT_EQ(got.status, head->status);
    body.erase(body.begin(), body.begin() + got.size);
  }
  EXPECT_EQ(body, Hex(payload));
  tpp_link_pkt p = Data(flags, channel, kind, seq, body);
  p.offset = offset;
  p.total_len = total_len;
  std::int32_t rc = 0;
  EXPECT_EQ(BuildData(p, head, &rc), packet);
  EXPECT_EQ(rc, TPP_LINK_OK);
}

/// The ACK in hex parses to these fields.
void CheckAck(const char* hex, std::uint8_t flags, std::uint8_t channel,
              std::uint8_t status, std::uint8_t seq, std::uint32_t offset) {
  const Parsed r = Parse(Hex(hex));
  ASSERT_EQ(r.rc, TPP_LINK_OK);
  EXPECT_EQ(r.pkt.type, TPP_LINK_PT_ACK);
  EXPECT_EQ(r.pkt.flags, flags);
  EXPECT_EQ(r.pkt.channel, channel);
  EXPECT_EQ(r.pkt.status, status);
  EXPECT_EQ(r.pkt.seq, seq);
  EXPECT_EQ(r.pkt.offset, offset);
  tpp_link_pkt p = {};
  p.flags = flags;
  p.channel = channel;
  p.status = status;
  p.seq = seq;
  p.offset = offset;
  EXPECT_EQ(BuildAck(p), Hex(hex));
}

TEST(Examples, X1PublishOnBle) {
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_PUBLISH, 32, 0, 0, 0);
  CheckData("10 10 07 20 08 CC 21 10 90 1C", 0, 1, 0, 7, 0, 0, &h, "08 CC 21 10 90 1C");
}

TEST(Examples, X2RequestAckReplyAck) {
  const tpp_link_msg_head req = Head(TPP_LINK_KIND_REQUEST, 33, 1, 5000, 0);
  const tpp_link_msg_head rep = Head(TPP_LINK_KIND_REPLY, 0, 1, 0, 0);
  CheckData("12 21 00 21 01 00 88 27 08 D0 0F", TPP_LINK_PF_ACKREQ, 2, 1, 0, 0, 0, &req,
            "08 D0 0F");
  CheckAck("20 20 00", 0, 2, 0, 0, 0);
  CheckData("12 22 00 01 00 00 08 D0 0F", TPP_LINK_PF_ACKREQ, 2, 2, 0, 0, 0, &rep,
            "08 D0 0F");
}

TEST(Examples, X3HellosAndSetup) {
  struct Row {
    const char* hex;
    std::uint8_t e;
    std::uint32_t mine, echo;
    std::uint16_t message;
    std::uint8_t window;
  };
  const Row rows[] = {{"00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00", 0,
                       0x11223344u, 0, 1024, 8},
                      {"00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00", 0,
                       0xA1B2C3D4u, 0x11223344u, 256, 4},
                      {"01 11 44 33 22 11 D4 C3 B2 A1 F4 00 00 04 08 01 03 00", 1,
                       0x11223344u, 0xA1B2C3D4u, 1024, 8},
                      {"01 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00", 1,
                       0xA1B2C3D4u, 0x11223344u, 256, 4}};
  for (const Row& row : rows) {
    const Parsed r = Parse(Hex(row.hex));
    ASSERT_EQ(r.rc, TPP_LINK_OK);
    EXPECT_EQ(r.pkt.type, TPP_LINK_PT_HELLO);
    EXPECT_EQ(r.pkt.flags, row.e);
    EXPECT_EQ(r.pkt.versions, 0x11);
    EXPECT_EQ(r.pkt.my_nonce, row.mine);
    EXPECT_EQ(r.pkt.echo_nonce, row.echo);
    EXPECT_EQ(r.pkt.max_packet, 244);
    EXPECT_EQ(r.pkt.max_message, row.message);
    EXPECT_EQ(r.pkt.frag_window, row.window);
    EXPECT_EQ(r.pkt.capabilities, 1);
    EXPECT_EQ(r.pkt.names_count, 3);
    EXPECT_EQ(BuildHello(r.pkt), Hex(row.hex));
  }
  CheckData("12 00 00 01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03 01 01",
            TPP_LINK_PF_ACKREQ, 0, 0, 0, 0, 0, nullptr,
            "01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03 01 01");
  CheckAck("20 00 00", 0, 0, 0, 0, 0);
}

TEST(Examples, X4FragmentsAndProgressAcks) {
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_PUBLISH, 35, 0, 0, 0);
  const std::uint8_t f = TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ;
  CheckData("13 30 00 00 28 23 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D", f, 3, 0, 0, 0,
            40, &h, "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D");
  CheckData("13 30 00 0E 0E 0F 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D", f, 3, 0, 0, 14,
            0, nullptr, "0E 0F 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D");
  CheckData("13 30 00 1E 1E 1F 20 21 22 23 24 25 26 27", f, 3, 0, 0, 30, 0, nullptr,
            "1E 1F 20 21 22 23 24 25 26 27");
  CheckAck("20 30 00", 0, 3, 0, 0, 0);
  CheckAck("21 30 00 0E", TPP_LINK_PF_PROGRESS, 3, 0, 0, 14);
  CheckAck("21 30 00 1E", TPP_LINK_PF_PROGRESS, 3, 0, 0, 30);
}

TEST(Examples, X7FragmentedSetup) {
  const std::uint8_t f = TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ;
  CheckData("13 00 00 00 12 01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03", f, 0, 0, 0, 0,
            18, nullptr, "01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03");
  CheckData("13 00 00 0F 02 01 04", f, 0, 0, 0, 15, 0, nullptr, "02 01 04");
}

TEST(Examples, AckStatusesAndTheLargestChannel) {
  CheckAck("20 F7 FF", 0, 15, 7, 255, 0);
  CheckAck("20 13 05", 0, 1, 3, 5, 0);
}

// Serial binding: packet, CRC trailer (sender's nonce first), COBS, delimiter.
Bytes SerialFrame(std::uint32_t first, std::uint32_t second, const Bytes& packet) {
  std::uint32_t crc = 0;
  EXPECT_EQ(tpp_link_crc32_packet(first, second, packet.data(),
                                  static_cast<std::uint32_t>(packet.size()), &crc),
            TPP_LINK_OK);
  Bytes content = packet;
  for (int i = 0; i < 4; ++i) {
    content.push_back(static_cast<std::uint8_t>(crc >> (8 * i)));
  }
  Bytes frame(content.size() + 8);
  std::uint32_t n = 0;
  EXPECT_EQ(
      tpp_link_cobs_encode(content.data(), static_cast<std::uint32_t>(content.size()),
                           frame.data(), static_cast<std::uint32_t>(frame.size()), &n),
      TPP_LINK_OK);
  frame.resize(n);
  frame.push_back(0);
  return frame;
}

TEST(Examples, X1AndX5OnASerialLink) {
  TPP_SKIP_WITHOUT_STREAM();
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_PUBLISH, 32, 0, 0, 0);
  const Bytes payload = Hex("08 CC 21 10 90 1C");
  const Bytes packet = BuildData(Data(0, 1, 0, 7, payload), &h);
  EXPECT_EQ(SerialFrame(0xA1B2C3D4u, 0x11223344u, packet),
            Hex("0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21 00"));
  const tpp_link_pkt hello = HelloA();
  EXPECT_EQ(
      SerialFrame(0, 0, BuildHello(hello)),
      Hex("01 06 11 44 33 22 11 01 01 01 02 F4 01 05 04 08 01 03 05 98 F3 EF 3C 00"));
}

}  // namespace
