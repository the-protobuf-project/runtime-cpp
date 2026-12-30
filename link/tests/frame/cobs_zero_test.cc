// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/frame/cobs_zero_test.cc COBS decoder (spec.md section 4.4): a 00 byte
 * anywhere in the input is an error, as a code byte and as a data byte inside a block.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/frame/cobs.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Cat;
using tpp_test::Counting;
using tpp_test::Hex;

// Decodes out of place into a buffer of exactly the input size.
std::int32_t Decode(const Bytes& in, Bytes* out) {
  out->assign(in.size(), 0);
  std::uint32_t n = 0;
  return tpp_link_cobs_decode(in.data(), static_cast<std::uint32_t>(in.size()),
                              out->data(), static_cast<std::uint32_t>(out->size()), &n);
}

// Decodes in place.
std::int32_t DecodeInPlace(Bytes buf) {
  std::uint32_t n = 0;
  const std::uint32_t len = static_cast<std::uint32_t>(buf.size());
  return tpp_link_cobs_decode(buf.data(), len, buf.data(), len, &n);
}

TEST(CobsZero, ZeroDataByteInsideABlockIsAnError) {
  Bytes out;
  EXPECT_EQ(Decode(Hex("02 00"), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Decode(Hex("03 11 00"), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Decode(Hex("03 00 11"), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Decode(Hex("03 00 00"), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Decode(Hex("02 11 03 22 00"), &out),
            TPP_LINK_E_INVALID_ARGUMENT);  // in a later block
}

TEST(CobsZero, SameResultInPlace) {
  EXPECT_EQ(DecodeInPlace(Hex("02 00")), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(DecodeInPlace(Hex("03 11 00")), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(DecodeInPlace(Hex("03 00 11")), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(DecodeInPlace(Hex("01 01")), TPP_LINK_OK);
}

TEST(CobsZero, ZeroAsTheLastDataByteOfA254ByteBlock) {
  Bytes block = Counting(254, 1);
  block.back() = 0;  // 01 02 ... FD 00
  Bytes out;
  EXPECT_EQ(Decode(Cat(Hex("FF"), block), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(DecodeInPlace(Cat(Hex("FF"), block)), TPP_LINK_E_INVALID_ARGUMENT);
  // The same block followed by another block, and with the 00 as the first byte.
  EXPECT_EQ(Decode(Cat(Cat(Hex("FF"), block), Hex("02 07")), &out),
            TPP_LINK_E_INVALID_ARGUMENT);
  block = Counting(254, 1);
  block.front() = 0;
  EXPECT_EQ(Decode(Cat(Hex("FF"), block), &out), TPP_LINK_E_INVALID_ARGUMENT);
  // The block with no 00 still decodes.
  EXPECT_EQ(Decode(Cat(Hex("FF"), Counting(254, 1)), &out), TPP_LINK_OK);
}

TEST(CobsZero, ZeroIsAnErrorEvenWhenTheOutputIsTooSmall) {
  const Bytes in = Hex("03 11 00");
  std::uint8_t out[1] = {};
  std::uint32_t n = 0;
  EXPECT_EQ(tpp_link_cobs_decode(in.data(), 3, out, 0, &n), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
