// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/random_test.cc Random round trips with a fixed seed, every cut
 * of every packet, and garbage: no input reads or writes outside its buffer.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

/// A random number from 0 to max; short values as likely as long ones.
std::uint32_t RandomUpTo(
    Rng* rng, std::uint32_t max) {  // 0..max, short values as likely as long ones
  return (rng->Next() >> (31 - rng->Below(32))) % (max + 1);
}

/// A built packet with what went into it: the payload, the message head when it has one,
/// and the parsed packet.
struct Built {
  Bytes packet, payload;
  bool has_head = false;
  tpp_link_msg_head head = {};
  tpp_link_pkt pkt = {};
};

// A random valid DATA packet: whole, first fragment or continuation.
Built RandomData(Rng* rng) {
  Built b;
  const bool frag = rng->Below(2) == 0;
  const bool first = !frag || rng->Below(3) == 0;
  const std::uint32_t channel = rng->Below(16);
  b.payload = rng->Fill(frag ? 1 + rng->Below(40) : rng->Below(40), 3);
  std::uint8_t flags = static_cast<std::uint8_t>(
      (frag ? TPP_LINK_PF_FRAG : 0) | (rng->Below(2) != 0 ? TPP_LINK_PF_ACKREQ : 0));
  std::uint32_t kind = rng->Below(16);
  if (first && channel != 0) {
    kind =
        rng->Below(frag ? 3 : 4);  // a fragmented CANCEL would carry a payload: MALFORMED
    b.has_head = true;
    b.head = Head(static_cast<std::uint8_t>(kind),
                  static_cast<std::uint16_t>(1 + RandomUpTo(rng, 16382)),
                  static_cast<std::uint16_t>(1 + RandomUpTo(rng, 65534)),
                  1 + RandomUpTo(rng, 2097150), rng->Byte());
    if (kind == TPP_LINK_KIND_CANCEL) {
      b.payload.clear();
    }
    if (frag && b.payload.empty()) {
      b.payload = Bytes(1, 7);
    }
  }
  b.pkt = Data(flags, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(kind),
               rng->Byte(), b.payload);
  if (frag) {
    b.pkt.offset = first ? 0 : 1 + RandomUpTo(rng, 65533);
    b.pkt.total_len =
        first ? static_cast<std::uint32_t>(b.payload.size()) +
                    RandomUpTo(rng, 65535 - static_cast<std::uint32_t>(b.payload.size()))
              : 0;
  }
  std::int32_t rc = 0;
  b.packet = BuildData(b.pkt, b.has_head ? &b.head : nullptr, &rc);
  EXPECT_EQ(rc, TPP_LINK_OK);
  return b;
}

TEST(Random, DataRoundTrips) {
  Rng rng(0xC0FFEEu);
  for (int i = 0; i < 3000; ++i) {
    const Built b = RandomData(&rng);
    const Parsed r = Parse(b.packet);
    ASSERT_EQ(r.rc, TPP_LINK_OK);
    EXPECT_EQ(r.pkt.type, TPP_LINK_PT_DATA);
    EXPECT_EQ(r.pkt.flags, b.pkt.flags);
    EXPECT_EQ(r.pkt.channel, b.pkt.channel);
    EXPECT_EQ(r.pkt.kind, b.pkt.kind);
    EXPECT_EQ(r.pkt.seq, b.pkt.seq);
    EXPECT_EQ(r.pkt.offset, b.pkt.offset);
    EXPECT_EQ(r.pkt.total_len, b.pkt.total_len);
    Bytes body = r.body;
    if (b.has_head) {
      tpp_link_msg_head h = {};
      ASSERT_EQ(tpp_link_pkt_head(b.pkt.kind, body.data(),
                                  static_cast<std::uint32_t>(body.size()), &h),
                TPP_LINK_OK);
      EXPECT_EQ(h.id, b.head.kind <= 1 ? b.head.id : 0);
      EXPECT_EQ(h.call_id, b.head.kind >= 1 ? b.head.call_id : 0);
      EXPECT_EQ(h.deadline_ms, b.head.kind == 1 ? b.head.deadline_ms : 0u);
      EXPECT_EQ(h.status, b.head.kind == 2 ? b.head.status : 0);
      body.erase(body.begin(), body.begin() + h.size);
    }
    EXPECT_EQ(body, b.payload);
  }
}

TEST(Random, AckAndHelloRoundTrips) {
  Rng rng(42);
  for (int i = 0; i < 2000; ++i) {
    tpp_link_pkt a = {};
    a.channel = static_cast<std::uint8_t>(rng.Below(16));
    a.seq = rng.Byte();
    if (rng.Below(2) == 0) {
      a.flags = TPP_LINK_PF_PROGRESS;
      a.offset = 1 + RandomUpTo(&rng, 65533);
    } else {
      a.status = static_cast<std::uint8_t>(rng.Below(8));
    }
    const Bytes bytes = BuildAck(a);
    const Parsed r = Parse(bytes);
    ASSERT_EQ(r.rc, TPP_LINK_OK);
    EXPECT_EQ(r.pkt.flags, a.flags);
    EXPECT_EQ(r.pkt.channel, a.channel);
    EXPECT_EQ(r.pkt.status, a.status);
    EXPECT_EQ(r.pkt.seq, a.seq);
    EXPECT_EQ(r.pkt.offset, a.offset);
    tpp_link_pkt h = HelloA();
    h.flags = static_cast<std::uint8_t>(rng.Below(2));
    h.versions = static_cast<std::uint8_t>(0x11 + rng.Below(2) * 0x10);
    h.my_nonce = 1 + rng.Next() % 0xFFFFFFFFu;
    h.echo_nonce = rng.Next();
    h.max_packet = static_cast<std::uint16_t>(20 + rng.Below(65516));
    h.max_message = static_cast<std::uint16_t>(1 + rng.Below(65535));
    h.frag_window = static_cast<std::uint8_t>(1 + rng.Below(255));
    h.capabilities = static_cast<std::uint8_t>(rng.Below(2));
    h.names_count = static_cast<std::uint16_t>(rng.Below(12257));
    const Parsed p = Parse(BuildHello(h));
    ASSERT_EQ(p.rc, TPP_LINK_OK);
    EXPECT_EQ(std::memcmp(&p.pkt.my_nonce, &h.my_nonce, 4), 0);
    EXPECT_EQ(p.pkt.echo_nonce, h.echo_nonce);
    EXPECT_EQ(p.pkt.max_packet, h.max_packet);
    EXPECT_EQ(p.pkt.max_message, h.max_message);
    EXPECT_EQ(p.pkt.frag_window, h.frag_window);
    EXPECT_EQ(p.pkt.names_count, h.names_count);
    EXPECT_EQ(p.pkt.versions, h.versions);
    EXPECT_EQ(p.pkt.flags, h.flags);
  }
}

TEST(Random, EveryCutOfEveryPacket) {
  Rng rng(7);
  std::vector<Bytes> packets = {
      Hex("00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00"),
      Hex("20 30 00"),
      Hex("21 30 00 AC 02"),
      Hex("13 30 00 00 28 23 00 01 02 03"),
      Hex("13 30 00 FE FF 03 AA BB"),
      Hex("12 21 00 21 01 00 88 27 08 D0 0F")};
  for (int i = 0; i < 300; ++i) {
    packets.push_back(RandomData(&rng).packet);
  }
  for (const Bytes& full : packets) {
    const Parsed whole = Parse(full);
    ASSERT_EQ(whole.rc, TPP_LINK_OK);
    const std::size_t fixed =
        full.size() -
        whole.body.size();  // 0 body for ACK and HELLO: their fixed part is all
    for (std::size_t len = 0; len < full.size(); ++len) {
      const Parsed cut =
          Parse(Bytes(full.begin(), full.begin() + static_cast<std::ptrdiff_t>(len)));
      if (cut.rc == TPP_LINK_OK) {
        EXPECT_EQ(cut.pkt.type, whole.pkt.type);
        if (whole.pkt.type == TPP_LINK_PT_DATA) {
          EXPECT_EQ(len - cut.body.size(), fixed);  // the same header, a shorter body
        }
      } else {
        EXPECT_EQ(cut.rc, TPP_LINK_E_INVALID_ARGUMENT);
        EXPECT_TRUE(cut.pkt.drop == TPP_LINK_C_TRUNCATED ||
                    cut.pkt.drop == TPP_LINK_C_BAD_FRAGMENT);
      }
    }
  }
}

TEST(Random, GarbageParsesWithoutLeavingTheBufferAndRebuildsToTheSameBytes) {
  Rng rng(0xBADF00Du);
  int parsed = 0;
  for (int i = 0; i < 60000; ++i) {
    Bytes in = rng.Fill(rng.Below(30), 4);
    if (!in.empty() && rng.Below(4) != 0) {
      in[0] = static_cast<std::uint8_t>((rng.Below(3) << 4) | rng.Below(4));
    }
    const Parsed r = Parse(in);
    if (r.rc != TPP_LINK_OK) {
      EXPECT_GE(r.pkt.drop, static_cast<std::uint8_t>(TPP_LINK_C_BAD_FORMAT));
      EXPECT_LE(r.pkt.drop, static_cast<std::uint8_t>(TPP_LINK_C_BAD_HELLO));
      continue;
    }
    ++parsed;
    std::int32_t rc = 0;
    if (r.pkt.type == TPP_LINK_PT_DATA) {
      tpp_link_pkt p = r.pkt;
      p.body = r.body.data();
      const Bytes again = BuildData(p, nullptr, &rc);
      if (rc == TPP_LINK_OK) {
        EXPECT_EQ(again,
                  in);  // the header stays inside body here, so it is the same bytes
      }
    } else if (r.pkt.type == TPP_LINK_PT_ACK) {
      const Bytes again = BuildAck(r.pkt, &rc);
      if (rc == TPP_LINK_OK) {
        EXPECT_EQ(again, Bytes(in.begin(),
                               in.begin() + static_cast<std::ptrdiff_t>(again.size())));
      }
    } else {
      EXPECT_EQ(Parse(BuildHello(r.pkt, &rc)).rc, TPP_LINK_OK);
    }
  }
  EXPECT_GT(parsed, 1000);
}

}  // namespace
