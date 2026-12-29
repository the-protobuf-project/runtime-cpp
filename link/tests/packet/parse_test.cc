/** @file link/tests/packet/parse_test.cc Parse of valid packets in their odd forms, the fragment room of section 6.1 (X6) and the 1024-byte transfer. @ingroup link_tests */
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
  const Parsed r = Parse(Hex("13 30 00 00 03 23 AA BB AC"));  // total_len 3 and 3 payload bytes after the id: the caller decides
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
      "06 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00",        // flag bits 3-1 set
      "00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 FF 03 00",        // capability bits 7-1 set
      "00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00 DE AD",  // longer than 18 bytes
      "00 21 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00",        // versions 1 to 2
      "00 FF D4 C3 B2 A1 00 00 00 00 14 00 01 00 01 00 E0 2F",        // 15..15, packet 20, message 1, window 1, names 12256
  };
  for (const char* hex : odd) {
    const Parsed r = Parse(Hex(hex));
    EXPECT_EQ(r.rc, TPP_LINK_OK);
  }
  EXPECT_EQ(Parse(Hex(odd[0])).pkt.flags, 0);  // bits 3-1 are dropped from the view; E is bit 0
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
  EXPECT_EQ(tpp_link_pkt_parse(nullptr, 0, &p), TPP_LINK_E_INVALID_ARGUMENT);  // a drop (TRUNCATED), not a crash
  EXPECT_EQ(p.drop, TPP_LINK_C_TRUNCATED);
}

TEST(Room, FragmentRowsOfTheTableX6) {
  struct Row { std::uint32_t size, offset, head, room; };
  const Row rows[] = {
      {20, 0, 1 + 1, 14},       // first fragment, id <= 127, total_len <= 127: header 6
      {20, 0, 2 + 1, 13},       // total_len 128..16383: header 7
      {20, 0, 3 + 1, 12},       // total_len 16384..65535: header 8
      {20, 127, 0, 16},         // continuation, offset <= 127: header 4
      {20, 128, 0, 15},         // offset 128..16383: header 5
      {20, 16383, 0, 15},
      {20, 16384, 0, 14},       // offset 16384..65534: header 6
      {20, 65534, 0, 14},
      {244, 0, 2 + 1, 237},     // the 1024-byte transfer at 244
      {20, 0, 2 + 2, 12},       // a 2-byte id: header 8
  };
  for (const Row& r : rows) {
    std::uint32_t room = 0;
    EXPECT_EQ(tpp_link_pkt_room(r.size, r.offset, r.head, &room), TPP_LINK_OK);
    EXPECT_EQ(room, r.room);
  }
}

TEST(Room, RefusesWhatCannotCarryAByte) {
  std::uint32_t room = 5;
  EXPECT_EQ(tpp_link_pkt_room(20, 0, 16, &room), TPP_LINK_E_INVALID_ARGUMENT);  // 3 + 1 + 16 = 20: no byte left
  EXPECT_EQ(room, 0u);
  EXPECT_EQ(tpp_link_pkt_room(20, 0, 15, &room), TPP_LINK_OK);
  EXPECT_EQ(room, 1u);
  EXPECT_EQ(tpp_link_pkt_room(20, 65535, 0, &room), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_room(65536, 0, 0, &room), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_pkt_room(20, 0, 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

struct Transfer {
  std::size_t packets = 0, header_bytes = 0, first = 0, last = 0;
};

// Cuts a 1024-byte acknowledged PUBLISH (channel 3, id 32) into packets of size, as in X6, builds each, parses each again,
// and reassembles the payload.
Transfer Send1024(std::uint32_t size) {
  const Bytes payload = Counting(1024, 0);
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_PUBLISH, 32, 0, 0, 0);
  Transfer t;
  Bytes got;
  std::uint32_t offset = 0;
  while (offset < payload.size()) {
    std::uint32_t room = 0;
    const std::uint32_t head = offset == 0 ? 2u + 1u : 0u;  // total_len (2 bytes) and the id
    if (offset == 0 && 3 + 1 + payload.size() <= size) room = static_cast<std::uint32_t>(payload.size());
    else EXPECT_EQ(tpp_link_pkt_room(size, offset, head, &room), TPP_LINK_OK);
    const std::uint32_t n = std::min<std::uint32_t>(room, static_cast<std::uint32_t>(payload.size()) - offset);
    const Bytes part(payload.begin() + offset, payload.begin() + offset + n);
    tpp_link_pkt p = Data(TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ, 3, 0, 0, part);
    p.offset = offset;
    p.total_len = 1024;
    std::int32_t rc = 0;
    const Bytes packet = BuildData(p, offset == 0 ? &h : nullptr, &rc);
    EXPECT_EQ(rc, TPP_LINK_OK);
    EXPECT_LE(packet.size(), size);
    const Parsed r = Parse(packet);
    EXPECT_EQ(r.rc, TPP_LINK_OK);
    EXPECT_EQ(r.pkt.offset, offset);
    const std::size_t skip = offset == 0 ? 1 : 0;  // the id
    got.insert(got.end(), r.body.begin() + static_cast<std::ptrdiff_t>(skip), r.body.end());
    t.header_bytes += packet.size() - n;
    if (t.packets == 0) t.first = n;
    t.last = n;
    t.packets++;
    offset += n;
  }
  EXPECT_EQ(got, payload);
  return t;
}

TEST(Room, TheTransferOf1024BytesAt20Bytes) {
  const Transfer t = Send1024(20);
  EXPECT_EQ(t.packets, 68u);
  EXPECT_EQ(t.header_bytes, 334u);
  EXPECT_EQ(t.first, 13u);
  EXPECT_EQ(t.last, 13u);
}

TEST(Room, TheTransferOf1024BytesAt1396BytesIsOneWholePacket) {
  const Bytes payload = Counting(1024, 0);
  const tpp_link_msg_head h = Head(TPP_LINK_KIND_PUBLISH, 32, 0, 0, 0);
  const Bytes packet = BuildData(Data(TPP_LINK_PF_ACKREQ, 3, 0, 0, payload), &h);
  EXPECT_EQ(packet.size(), 4u + 1024u);  // header 4, payload 1024
  EXPECT_LE(packet.size(), 1396u);
}

TEST(Room, TheTransferOf1024BytesAt244Bytes) {
  const Transfer t = Send1024(244);
  EXPECT_EQ(t.packets, 5u);
  EXPECT_EQ(t.header_bytes, 27u);
  EXPECT_EQ(t.first, 237u);
  EXPECT_EQ(t.last, 70u);
}

}  // namespace
