// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/varint_test.cc Varints (spec.md section 1): minimal form only,
 * every length, the limits, and the bounds of both directions. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/core/packet/packet.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Guarded;
using tpp_test::Hex;
using tpp_test::Rng;

/// The varint of v.
Bytes Put(std::uint32_t v) {
  std::uint8_t buf[8] = {};
  std::uint32_t used = 0;
  EXPECT_EQ(tpp_link_varint_put(v, buf, sizeof buf, &used), TPP_LINK_OK);
  return Bytes(buf, buf + used);
}

// 0: read; otherwise the error code. *value and *used only when 0.
std::int32_t Get(const Bytes& in, std::uint32_t max, std::uint32_t* value,
                 std::uint32_t* used) {
  return tpp_link_varint_get(in.data(), static_cast<std::uint32_t>(in.size()), max, value,
                             used);
}

TEST(Varint, LengthsAtEveryBoundary) {
  struct Row {
    std::uint32_t value;
    const char* bytes;
  };
  const Row rows[] = {{0, "00"},
                      {1, "01"},
                      {127, "7F"},
                      {128, "80 01"},
                      {5000, "88 27"},
                      {16383, "FF 7F"},
                      {16384, "80 80 01"},
                      {65534, "FE FF 03"},
                      {65535, "FF FF 03"},
                      {2097151, "FF FF 7F"},
                      {2097152, "80 80 80 01"},
                      {0x0FFFFFFFu, "FF FF FF 7F"},
                      {0x10000000u, "80 80 80 80 01"},
                      {0xFFFFFFFFu, "FF FF FF FF 0F"}};
  for (const Row& r : rows) {
    EXPECT_EQ(Put(r.value), Hex(r.bytes));
    std::uint32_t v = 99;
    std::uint32_t used = 99;
    EXPECT_EQ(Get(Hex(r.bytes), 5, &v, &used), TPP_LINK_OK);
    EXPECT_EQ(v, r.value);
    EXPECT_EQ(used, Hex(r.bytes).size());
  }
}

TEST(Varint, ExamplesOfTheSpec) {
  EXPECT_EQ(Put(32), Hex("20"));       // X1 id
  EXPECT_EQ(Put(5000), Hex("88 27"));  // X2 deadline
  EXPECT_EQ(Put(1024), Hex("80 08"));  // X6 total_len
}

TEST(Varint, NonMinimalIsRejected) {
  std::uint32_t v = 0;
  std::uint32_t used = 0;
  EXPECT_EQ(Get(Hex("80 00"), 3, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("81 00"), 3, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("FF 80 00"), 3, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("80 80 80 80 00"), 5, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Varint, TooLongForMaxBytes) {
  std::uint32_t v = 0;
  std::uint32_t used = 0;
  EXPECT_EQ(Get(Hex("80 80 01"), 2, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("80 80 80 01"), 3, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("80 01"), 2, &v, &used), TPP_LINK_OK);
  EXPECT_EQ(Get(Hex("01"), 0, &v, &used),
            TPP_LINK_E_INVALID_ARGUMENT);  // nothing may be read
}

TEST(Varint, MoreThan32BitsIsRejected) {
  std::uint32_t v = 0;
  std::uint32_t used = 0;
  EXPECT_EQ(Get(Hex("FF FF FF FF 10"), 5, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Get(Hex("80 80 80 80 80 01"), 9, &v, &used),
            TPP_LINK_E_INVALID_ARGUMENT);  // never more than 5 bytes
  EXPECT_EQ(Get(Hex("FF FF FF FF 8F 01"), 5, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Varint, CutOffIsRejectedAtEveryLength) {
  const Bytes full = Hex("FF FF FF FF 0F");
  for (std::size_t len = 0; len < full.size(); ++len) {
    std::uint32_t v = 0;
    std::uint32_t used = 0;
    EXPECT_EQ(Get(Bytes(full.begin(), full.begin() + static_cast<std::ptrdiff_t>(len)), 5,
                  &v, &used),
              TPP_LINK_E_INVALID_ARGUMENT);
  }
}

TEST(Varint, TrailingBytesAreNotPartOfIt) {
  std::uint32_t v = 0;
  std::uint32_t used = 0;
  EXPECT_EQ(Get(Hex("88 27 FF FF"), 3, &v, &used), TPP_LINK_OK);
  EXPECT_EQ(v, 5000u);
  EXPECT_EQ(used, 2u);
}

TEST(Varint, RandomValuesRoundTripWithTheShortestForm) {
  Rng rng(555);
  for (int i = 0; i < 5000; ++i) {
    const std::uint32_t v = rng.Next() >> rng.Below(32);
    const Bytes enc = Put(v);
    std::uint32_t got = 0;
    std::uint32_t used = 0;
    ASSERT_EQ(Get(enc, 5, &got, &used), TPP_LINK_OK);
    EXPECT_EQ(got, v);
    EXPECT_EQ(used, enc.size());
    EXPECT_EQ(enc.size(), v < 0x80u         ? 1u
                          : v < 0x4000u     ? 2u
                          : v < 0x200000u   ? 3u
                          : v < 0x10000000u ? 4u
                                            : 5u);
  }
}

TEST(Varint, EveryTwoByteInputIsEitherMinimalOrRejected) {
  for (std::uint32_t a = 0; a < 256; ++a) {
    for (std::uint32_t b = 0; b < 256; ++b) {
      const Bytes in = {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b)};
      std::uint32_t v = 0;
      std::uint32_t used = 0;
      if (Get(in, 5, &v, &used) == TPP_LINK_OK) {
        EXPECT_EQ(Put(v), Bytes(in.begin(),
                                in.begin() +
                                    used));  // what is accepted is what the writer writes
      }
    }
  }
}

TEST(Varint, PutNeverWritesPastCap) {
  for (std::size_t cap = 0; cap < 8; ++cap) {
    Guarded g(cap);
    std::uint32_t used = 0;
    const std::int32_t rc = tpp_link_varint_put(0x12345678u, g.data(),
                                                static_cast<std::uint32_t>(cap), &used);
    EXPECT_TRUE(g.Intact());
    EXPECT_EQ(rc, cap < 5 ? TPP_LINK_E_BUFFER_TOO_SMALL : TPP_LINK_OK);
    EXPECT_EQ(used, 5u);
  }
}

TEST(Varint, BadArguments) {
  std::uint8_t buf[4] = {};
  std::uint32_t v = 0;
  std::uint32_t used = 0;
  EXPECT_EQ(tpp_link_varint_put(1, buf, 4, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_varint_put(1, nullptr, 4, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_varint_get(buf, 4, 3, nullptr, &used), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_varint_get(buf, 4, 3, &v, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_varint_get(nullptr, 4, 3, &v, &used), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
