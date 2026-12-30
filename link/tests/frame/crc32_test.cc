// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/frame/crc32_test.cc CRC-32/ISO-HDLC (spec.md section 4.3): the check
 * value, the worked examples X1 and X5, and the packet prefix. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/frame/crc32.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hex;
using tpp_test::Rng;

/// The CRC-32 of data.
std::uint32_t Crc(const Bytes& data) {
  std::uint32_t out = 0;
  EXPECT_EQ(tpp_link_crc32_update(0, data.data(), static_cast<std::uint32_t>(data.size()),
                                  &out),
            TPP_LINK_OK);
  return out;
}

/// The CRC-32 of a packet with its two prefix words.
std::uint32_t PacketCrc(std::uint32_t first, std::uint32_t second, const Bytes& packet) {
  std::uint32_t out = 0;
  EXPECT_EQ(tpp_link_crc32_packet(first, second, packet.data(),
                                  static_cast<std::uint32_t>(packet.size()), &out),
            TPP_LINK_OK);
  return out;
}

TEST(Crc32, CheckValue) {
  EXPECT_EQ(Crc(Hex("31 32 33 34 35 36 37 38 39")), TPP_LINK_CRC32_CHECK);
  EXPECT_EQ(TPP_LINK_CRC32_CHECK, 0xCBF43926u);
}

TEST(Crc32, EmptyInputKeepsTheValue) {
  std::uint32_t out = 99;
  EXPECT_EQ(tpp_link_crc32_update(0, nullptr, 0, &out), TPP_LINK_OK);
  EXPECT_EQ(out, 0u);
  EXPECT_EQ(tpp_link_crc32_update(0xCBF43926u, nullptr, 0, &out), TPP_LINK_OK);
  EXPECT_EQ(out, 0xCBF43926u);
}

TEST(Crc32, KnownValues) {
  EXPECT_EQ(Crc(Hex("00")), 0xD202EF8Du);
  EXPECT_EQ(Crc(Hex("00 00 00 00")), 0x2144DF1Cu);
  EXPECT_EQ(Crc(Hex("FF FF FF FF")), 0xFFFFFFFFu);
}

TEST(Crc32, ContinuesLikeZlib) {
  const Bytes all = Hex("31 32 33 34 35 36 37 38 39");
  for (std::uint32_t cut = 0; cut <= all.size(); ++cut) {
    std::uint32_t mid = 0;
    std::uint32_t end = 0;
    ASSERT_EQ(tpp_link_crc32_update(0, all.data(), cut, &mid), TPP_LINK_OK);
    ASSERT_EQ(tpp_link_crc32_update(mid, all.data() + cut,
                                    static_cast<std::uint32_t>(all.size()) - cut, &end),
              TPP_LINK_OK);
    EXPECT_EQ(end, TPP_LINK_CRC32_CHECK);
  }
}

TEST(Crc32, RandomSplitsEqualOneRun) {
  Rng rng(0x1234ABCDu);
  for (int round = 0; round < 200; ++round) {
    const Bytes data = rng.Fill(rng.Below(300), 4);
    const std::uint32_t cut =
        data.empty() ? 0 : rng.Below(static_cast<std::uint32_t>(data.size()) + 1);
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    ASSERT_EQ(tpp_link_crc32_update(0, data.data(), cut, &a), TPP_LINK_OK);
    ASSERT_EQ(tpp_link_crc32_update(a, data.data() + cut,
                                    static_cast<std::uint32_t>(data.size()) - cut, &b),
              TPP_LINK_OK);
    EXPECT_EQ(b, Crc(data));
  }
}

TEST(Crc32, SingleBitFlipChangesIt) {
  Bytes data = Hex("10 10 07 20 08 CC 21 10 90 1C");
  const std::uint32_t good = Crc(data);
  for (std::size_t i = 0; i < data.size() * 8; ++i) {
    data[i / 8] ^= static_cast<std::uint8_t>(1u << (i % 8));
    EXPECT_NE(Crc(data), good);
    data[i / 8] ^= static_cast<std::uint8_t>(1u << (i % 8));
  }
}

TEST(Crc32, X1SerialPrefixIsSenderThenReceiver) {
  const Bytes packet = Hex("10 10 07 20 08 CC 21 10 90 1C");
  EXPECT_EQ(PacketCrc(0xA1B2C3D4u, 0x11223344u, packet), 0x21C6D121u);  // B sends to A
  // The same bytes spelled out: prefix D4 C3 B2 A1 44 33 22 11, then the packet.
  EXPECT_EQ(Crc(tpp_test::Cat(Hex("D4 C3 B2 A1 44 33 22 11"), packet)), 0x21C6D121u);
  EXPECT_NE(PacketCrc(0x11223344u, 0xA1B2C3D4u, packet),
            0x21C6D121u);  // swapped nonces differ
}

TEST(Crc32, X5HelloUsesTheZeroPrefix) {
  const Bytes hello = Hex("00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00");
  EXPECT_EQ(PacketCrc(0, 0, hello), 0x3CEFF398u);
  EXPECT_EQ(Crc(tpp_test::Cat(Hex("00 00 00 00 00 00 00 00"), hello)), 0x3CEFF398u);
}

TEST(Crc32, OneDifferentNonceAlwaysChangesTheCrc) {
  const Bytes packet = Hex("12 21 00 21 01 00 88 27 08 D0 0F");
  const std::uint32_t base = PacketCrc(0x11223344u, 0xA1B2C3D4u, packet);
  Rng rng(7);
  for (int i = 0; i < 100; ++i) {
    const std::uint32_t other = rng.Next();
    if (other != 0xA1B2C3D4u) {
      EXPECT_NE(PacketCrc(0x11223344u, other, packet), base);
    }
    if (other != 0x11223344u) {
      EXPECT_NE(PacketCrc(other, 0xA1B2C3D4u, packet), base);
    }
  }
}

TEST(Crc32, PacketWithNoBytesIsThePrefixAlone) {
  std::uint32_t out = 0;
  EXPECT_EQ(tpp_link_crc32_packet(1, 2, nullptr, 0, &out), TPP_LINK_OK);
  EXPECT_EQ(out, Crc(Hex("01 00 00 00 02 00 00 00")));
}

TEST(Crc32, BadArguments) {
  std::uint32_t out = 0;
  const Bytes data = Hex("01");
  EXPECT_EQ(tpp_link_crc32_update(0, data.data(), 1, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_crc32_update(0, nullptr, 1, &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_crc32_packet(0, 0, data.data(), 1, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_crc32_packet(0, 0, nullptr, 1, &out), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
