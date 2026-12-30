// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/frame/cobs_test.cc COBS (spec.md section 4.4): the encoder table, the
 * decoder, round trips, cut inputs and the bounds of both. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/frame/cobs.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Cat;
using tpp_test::Counting;
using tpp_test::Guarded;
using tpp_test::Hex;
using tpp_test::Rng;

/// COBS of in.
Bytes Encode(const Bytes& in) {
  Bytes out(in.size() + in.size() / 254 + 8);
  std::uint32_t n = 0;
  EXPECT_EQ(tpp_link_cobs_encode(in.data(), static_cast<std::uint32_t>(in.size()),
                                 out.data(), static_cast<std::uint32_t>(out.size()), &n),
            TPP_LINK_OK);
  out.resize(n);
  return out;
}

// Decodes into a buffer of exactly the input size (the largest the output can be).
std::int32_t Decode(const Bytes& in, Bytes* out) {
  out->assign(in.size(), 0);
  std::uint32_t n = 0;
  const std::int32_t rc =
      tpp_link_cobs_decode(in.data(), static_cast<std::uint32_t>(in.size()), out->data(),
                           static_cast<std::uint32_t>(out->size()), &n);
  if (rc == TPP_LINK_OK) {
    out->resize(n);
  }
  return rc;
}

TEST(Cobs, EncoderTableOfSection44) {
  EXPECT_EQ(Encode(Hex("00")), Hex("01 01"));
  EXPECT_EQ(Encode(Hex("00 00")), Hex("01 01 01"));
  EXPECT_EQ(Encode(Hex("00 11 00")), Hex("01 02 11 01"));
  EXPECT_EQ(Encode(Hex("11 22 00 33")), Hex("03 11 22 02 33"));
  EXPECT_EQ(Encode(Hex("11 22 33 44")), Hex("05 11 22 33 44"));
  EXPECT_EQ(Encode(Hex("11 00 00 00")), Hex("02 11 01 01 01"));
}

TEST(Cobs, EncoderRunOf254) {
  const Bytes in = Counting(254, 1);  // 01 02 ... FE
  EXPECT_EQ(Encode(in), Cat(Hex("FF"), in));
}

TEST(Cobs, EncoderRunOf255) {
  const Bytes in = Counting(255, 1);  // 01 02 ... FF
  EXPECT_EQ(Encode(in), Cat(Cat(Hex("FF"), Counting(254, 1)), Hex("02 FF")));
}

TEST(Cobs, EmptyContentIsOneCodeByte) {
  EXPECT_EQ(Encode(Bytes()), Hex("01"));
  Bytes out;
  EXPECT_EQ(Decode(Hex("01"), &out), TPP_LINK_OK);
  EXPECT_TRUE(out.empty());
}

TEST(Cobs, FullRunThenZeroStartsTheNextBlock) {
  const Bytes run = Counting(254, 1);
  EXPECT_EQ(Encode(Cat(run, Hex("00"))), Cat(Cat(Hex("FF"), run), Hex("01 01")));
  EXPECT_EQ(Encode(Cat(Cat(run, run), Hex("07"))),
            Cat(Cat(Cat(Cat(Hex("FF"), run), Hex("FF")), run), Hex("02 07")));
  EXPECT_EQ(
      Encode(Cat(run, run)),
      Cat(Cat(Hex("FF"), run), Cat(Hex("FF"), run)));  // two full runs, no extra block
}

TEST(Cobs, X1AndX5FramesOfTheSpec) {
  EXPECT_EQ(Encode(Hex("10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21")),
            Hex("0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21"));
  EXPECT_EQ(
      Encode(Hex("00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00 98 F3 EF 3C")),
      Hex("01 06 11 44 33 22 11 01 01 01 02 F4 01 05 04 08 01 03 05 98 F3 EF 3C"));
}

TEST(Cobs, DecoderInvertsTheTable) {
  Bytes out;
  EXPECT_EQ(Decode(Hex("01 01"), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Hex("00"));
  EXPECT_EQ(Decode(Hex("01 02 11 01"), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Hex("00 11 00"));
  EXPECT_EQ(Decode(Hex("03 11 22 02 33"), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Hex("11 22 00 33"));
  EXPECT_EQ(Decode(Hex("02 11 01 01 01"), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Hex("11 00 00 00"));
  EXPECT_EQ(Decode(Cat(Hex("FF"), Counting(254, 1)), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Counting(254, 1));
  EXPECT_EQ(Decode(Cat(Cat(Hex("FF"), Counting(254, 1)), Hex("02 FF")), &out),
            TPP_LINK_OK);
  EXPECT_EQ(out, Counting(255, 1));
}

TEST(Cobs, DecoderAcceptsNonCanonicalInput) {
  Bytes out;
  // A full run followed by an empty last block: the canonical form has no 01.
  EXPECT_EQ(Decode(Cat(Cat(Hex("FF"), Counting(254, 1)), Hex("01")), &out), TPP_LINK_OK);
  EXPECT_EQ(out, Counting(254, 1));
  EXPECT_EQ(Decode(Cat(Cat(Hex("FF"), Counting(254, 1)), Hex("01 01")), &out),
            TPP_LINK_OK);
  EXPECT_EQ(out, Cat(Counting(254, 1), Hex("00")));
}

TEST(Cobs, DecoderErrors) {
  Bytes out;
  EXPECT_EQ(Decode(Hex("00"), &out), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Decode(Hex("05 11 22 33"), &out),
            TPP_LINK_E_INVALID_ARGUMENT);  // block runs past the end
  // A 00 data byte inside a block is an error too: see cobs_zero_test.cc.
  EXPECT_EQ(Decode(Bytes(), &out), TPP_LINK_OK);  // the empty input is the empty content
  EXPECT_TRUE(out.empty());
}

TEST(Cobs, RoundTripsWithAFixedSeed) {
  Rng rng(20240607u);
  const std::uint32_t zero_in[] = {0, 1, 2, 5, 40, 300};
  for (int round = 0; round < 600; ++round) {
    const std::uint32_t lengths[] = {rng.Below(40), 250 + rng.Below(12),
                                     500 + rng.Below(16), rng.Below(1200)};
    const Bytes in = rng.Fill(lengths[round % 4], zero_in[round % 6]);
    const Bytes enc = Encode(in);
    EXPECT_LE(
        enc.size(),
        in.empty() ? 1u : tpp_link_cobs_fmax(static_cast<std::uint32_t>(in.size())));
    for (std::uint8_t b : enc) {
      ASSERT_NE(b, 0);
    }
    Bytes dec;
    ASSERT_EQ(Decode(enc, &dec), TPP_LINK_OK);
    EXPECT_EQ(dec, in);
    // In place.
    Bytes buf = enc;
    std::uint32_t n = 0;
    ASSERT_EQ(
        tpp_link_cobs_decode(buf.data(), static_cast<std::uint32_t>(buf.size()),
                             buf.data(), static_cast<std::uint32_t>(buf.size()), &n),
        TPP_LINK_OK);
    buf.resize(n);
    EXPECT_EQ(buf, in);
  }
}

TEST(Cobs, EncodedLengthIsAtMostFmax) {
  for (std::uint32_t n = 1; n < 1100; n += 7) {
    Bytes worst(n, 1);
    EXPECT_LE(Encode(worst).size(), tpp_link_cobs_fmax(n));
  }
  EXPECT_EQ(tpp_link_cobs_fmax(248),
            249u);  // the example of 4.4: max_packet 244 with CRC
  EXPECT_EQ(tpp_link_cobs_fmax(255), 257u);
}

TEST(Cobs, DecodingEveryCutOfAFrameNeverFailsOutsideTheBuffer) {
  Rng rng(99);
  for (int round = 0; round < 40; ++round) {
    const Bytes enc = Encode(rng.Fill(60 + rng.Below(300), 6));
    for (std::size_t cut = 0; cut <= enc.size(); ++cut) {
      const Bytes part(enc.begin(), enc.begin() + static_cast<std::ptrdiff_t>(cut));
      Bytes out;
      const std::int32_t rc = Decode(part, &out);
      EXPECT_TRUE(rc == TPP_LINK_OK || rc == TPP_LINK_E_INVALID_ARGUMENT);
    }
  }
}

TEST(Cobs, EncoderNeverWritesPastCap) {
  const Bytes in = Hex("11 22 00 33 00 00 44");
  const Bytes want = Encode(in);
  for (std::size_t cap = 0; cap <= want.size() + 2; ++cap) {
    Guarded g(cap);
    std::uint32_t n = 77;
    const std::int32_t rc =
        tpp_link_cobs_encode(in.data(), static_cast<std::uint32_t>(in.size()), g.data(),
                             static_cast<std::uint32_t>(cap), &n);
    EXPECT_TRUE(g.Intact());
    if (cap < want.size()) {
      EXPECT_EQ(rc, TPP_LINK_E_BUFFER_TOO_SMALL);
    } else {
      EXPECT_EQ(rc, TPP_LINK_OK);
      EXPECT_EQ(g.Contents(n), want);
    }
  }
}

TEST(Cobs, DecoderNeverWritesPastCap) {
  const Bytes enc = Hex("03 11 22 02 33 01 01");
  Bytes full;
  ASSERT_EQ(Decode(enc, &full), TPP_LINK_OK);
  for (std::size_t cap = 0; cap <= full.size() + 2; ++cap) {
    Guarded g(cap);
    std::uint32_t n = 77;
    const std::int32_t rc =
        tpp_link_cobs_decode(enc.data(), static_cast<std::uint32_t>(enc.size()), g.data(),
                             static_cast<std::uint32_t>(cap), &n);
    EXPECT_TRUE(g.Intact());
    EXPECT_EQ(rc, cap < full.size() ? TPP_LINK_E_BUFFER_TOO_SMALL : TPP_LINK_OK);
  }
}

TEST(Cobs, BadArguments) {
  std::uint32_t n = 0;
  std::uint8_t out[4] = {};
  const Bytes in = Hex("01");
  EXPECT_EQ(tpp_link_cobs_encode(in.data(), 1, out, 4, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_encode(nullptr, 1, out, 4, &n), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_encode(in.data(), 1, nullptr, 4, &n),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_decode(in.data(), 1, out, 4, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_decode(nullptr, 1, out, 4, &n), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_encode(nullptr, 0, out, 4, &n),
            TPP_LINK_OK);  // the empty content needs no input pointer
  EXPECT_EQ(n, 1u);
}

}  // namespace
