// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/packet/room_test.cc The fragment room of section 6.1 (X6) and the transfer of 1024 bytes at 20, 244 and 1396-byte packets. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

TEST(Room, FragmentRowsOfTheTableX6) {
  struct Row {
    std::uint32_t size, offset, head, room;
  };
  const Row rows[] = {
      {20, 0, 1 + 1, 14},                        // first fragment, id <= 127, total_len <= 127: header 6
      {20, 0, 2 + 1, 13},                        // total_len 128..16383: header 7
      {20, 0, 3 + 1, 12},                        // total_len 16384..65535: header 8
      {20, 127, 0, 16},                          // continuation, offset <= 127: header 4
      {20, 128, 0, 15},                          // offset 128..16383: header 5
      {20, 16383, 0, 15}, {20, 16384, 0, 14},    // offset 16384..65534: header 6
      {20, 65534, 0, 14}, {244, 0, 2 + 1, 237},  // the 1024-byte transfer at 244
      {20, 0, 2 + 2, 12},                        // a 2-byte id: header 8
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

/// What one transfer took: the packets, the header bytes in all, and the size of the first and last packet.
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
    if (offset == 0 && 3 + 1 + payload.size() <= size) {
      room = static_cast<std::uint32_t>(payload.size());
    } else {
      EXPECT_EQ(tpp_link_pkt_room(size, offset, head, &room), TPP_LINK_OK);
    }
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
    if (t.packets == 0) {
      t.first = n;
    }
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
