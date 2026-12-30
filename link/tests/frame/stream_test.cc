// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/frame/stream_test.cc The stream frame splitter (spec.md section 4.4): frames, the empty frame, Fmax, overflow and resynchronisation. @ingroup link_tests */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/frame/cobs.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Guarded;
using tpp_test::Hex;
using tpp_test::Rng;

/// What one push gave: the result, and the frame when it is FRAME.
struct Event {
  std::uint32_t result;
  Bytes frame;  // for FRAME: the bytes in the buffer
  bool operator==(const Event& o) const {
    return result == o.result && frame == o.frame;
  }
};

// Pushes every byte; collects what is not MORE.
class Splitter {
 public:
  explicit Splitter(std::uint32_t fmax) : fmax_(fmax), buf_(fmax) {
    std::memset(&d_, 0, sizeof d_);
  }
  std::vector<Event> Feed(const Bytes& bytes) {
    std::vector<Event> out;
    for (std::uint8_t b : bytes) {
      std::uint32_t r = 99;
      EXPECT_EQ(tpp_link_cobs_stream_push(&d_, buf_.data(), fmax_, b, &r), TPP_LINK_OK);
      if (r == TPP_LINK_STREAM_MORE) {
        continue;
      }
      Event e{r, Bytes()};
      if (r == TPP_LINK_STREAM_FRAME) {
        e.frame = Bytes(buf_.data(), buf_.data() + d_.frame_len);
      }
      out.push_back(e);
    }
    return out;
  }
  const tpp_link_decoder& decoder() const {
    return d_;
  }

 private:
  std::uint32_t fmax_;
  Guarded buf_;
  tpp_link_decoder d_;
};

/// The event of a whole frame with these bytes.
Event Frame(const char* hex) {
  return Event{TPP_LINK_STREAM_FRAME, Hex(hex)};
}
/// An event of kind r with no bytes.
Event Kind(std::uint32_t r) {
  return Event{r, Bytes()};
}

TEST(Stream, OneFrame) {
  Splitter s(32);
  EXPECT_EQ(s.Feed(Hex("03 11 22 02 33 00")), std::vector<Event>{Frame("03 11 22 02 33")});
}

TEST(Stream, X1OnTheWireAfterAnIdleGap) {
  Splitter s(249);
  const auto ev = s.Feed(Hex("00 0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21 00"));
  ASSERT_EQ(ev.size(), 2u);
  EXPECT_EQ(ev[0], Kind(TPP_LINK_STREAM_EMPTY));  // the extra 00 in front
  EXPECT_EQ(ev[1], Frame("0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21"));
}

TEST(Stream, EmptyFramesAreReportedEachTime) {
  Splitter s(8);
  EXPECT_EQ(s.Feed(Hex("00 00 00")), (std::vector<Event>{Kind(TPP_LINK_STREAM_EMPTY), Kind(TPP_LINK_STREAM_EMPTY), Kind(TPP_LINK_STREAM_EMPTY)}));
}

TEST(Stream, BackToBackFramesAndTheBufferIsReused) {
  Splitter s(8);
  EXPECT_EQ(s.Feed(Hex("02 AA 00 03 BB CC 00 00 02 DD 00")),
            (std::vector<Event>{Frame("02 AA"), Frame("03 BB CC"), Kind(TPP_LINK_STREAM_EMPTY), Frame("02 DD")}));
}

TEST(Stream, AFrameOfExactlyFmaxIsLegal) {
  Splitter s(5);
  EXPECT_EQ(s.Feed(Hex("05 01 02 03 04 00")), std::vector<Event>{Frame("05 01 02 03 04")});
}

TEST(Stream, OneByteOverFmaxIsTooLongAndTheNextFrameIsFine) {
  Splitter s(5);
  EXPECT_EQ(s.Feed(Hex("06 01 02 03 04 05 00 02 AA 00")), (std::vector<Event>{Kind(TPP_LINK_STREAM_TOO_LONG), Frame("02 AA")}));
}

TEST(Stream, ManyBytesOverFmaxAreDiscardedUntilTheDelimiter) {
  Splitter s(4);
  Bytes in(1000, 0x7E);
  in.push_back(0);
  EXPECT_EQ(s.Feed(in), std::vector<Event>{Kind(TPP_LINK_STREAM_TOO_LONG)});
  EXPECT_EQ(s.decoder().frame_len, 0u);
}

TEST(Stream, OverflowThenImmediateDelimiterIsNotAnEmptyFrame) {
  Splitter s(1);
  EXPECT_EQ(s.Feed(Hex("11 22 00 00")), (std::vector<Event>{Kind(TPP_LINK_STREAM_TOO_LONG), Kind(TPP_LINK_STREAM_EMPTY)}));
}

TEST(Stream, Fmax0DropsEverythingAsTooLong) {
  Splitter s(0);
  EXPECT_EQ(s.Feed(Hex("01 00 00")), (std::vector<Event>{Kind(TPP_LINK_STREAM_TOO_LONG), Kind(TPP_LINK_STREAM_EMPTY)}));
}

TEST(Stream, ResynchronisesAtTheNextDelimiterAfterGarbage) {
  Splitter s(16);
  // Garbage is delivered as a frame (COBS and the CRC reject it later), the following good frame is intact.
  const auto ev = s.Feed(Hex("55 66 00 03 11 22 00"));
  ASSERT_EQ(ev.size(), 2u);
  EXPECT_EQ(ev[0], Frame("55 66"));
  EXPECT_EQ(ev[1], Frame("03 11 22"));
}

TEST(Stream, AFrameWithItsDelimiterLostMergesWithTheNext) {
  Splitter s(16);
  EXPECT_EQ(s.Feed(Hex("02 11 02 22 00")), std::vector<Event>{Frame("02 11 02 22")});
}

TEST(Stream, PartialFrameStaysUntilMoreBytesArrive) {
  Splitter s(16);
  EXPECT_TRUE(s.Feed(Hex("03 11")).empty());
  EXPECT_EQ(s.decoder().frame_len, 2u);
  EXPECT_EQ(s.Feed(Hex("22 00")), std::vector<Event>{Frame("03 11 22")});
}

// Fmax is not clamped (the decoder's frame_len is 32 bits): the largest one, 65535 + 4 (CRC) plus its COBS codes, is 65798 bytes.
TEST(Stream, FrameAbove65535FitsABufferOfFmax) {
  constexpr std::uint32_t kFmax = 65535u + 4u + (65535u + 4u + 253u) / 254u;
  ASSERT_EQ(kFmax, 65798u);
  ASSERT_EQ(tpp_link_cobs_fmax(65535u + 4u), kFmax);
  Guarded buf(kFmax);
  tpp_link_decoder d = {};
  std::uint32_t r = 99;
  for (std::uint32_t i = 0; i < kFmax; ++i) {
    ASSERT_EQ(tpp_link_cobs_stream_push(&d, buf.data(), kFmax, 1, &r), TPP_LINK_OK);
    ASSERT_EQ(r, TPP_LINK_STREAM_MORE);
  }
  EXPECT_EQ(d.frame_len, kFmax);  // not cut at 65535
  ASSERT_EQ(tpp_link_cobs_stream_push(&d, buf.data(), kFmax, 0, &r), TPP_LINK_OK);
  EXPECT_EQ(r, TPP_LINK_STREAM_FRAME);
  EXPECT_EQ(d.frame_len, kFmax);
  EXPECT_TRUE(buf.Intact());
}

TEST(Stream, OneByteAboveFmaxIsTooLongEvenAbove65535) {
  constexpr std::uint32_t kFmax = 65798u;
  Guarded buf(kFmax);
  tpp_link_decoder d = {};
  std::uint32_t r = 99;
  for (std::uint32_t i = 0; i < kFmax + 1u; ++i) {
    ASSERT_EQ(tpp_link_cobs_stream_push(&d, buf.data(), kFmax, 1, &r), TPP_LINK_OK);
  }
  ASSERT_EQ(tpp_link_cobs_stream_push(&d, buf.data(), kFmax, 0, &r), TPP_LINK_OK);
  EXPECT_EQ(r, TPP_LINK_STREAM_TOO_LONG);
  EXPECT_EQ(d.frame_len, 0u);
  EXPECT_TRUE(buf.Intact());
}

TEST(Stream, RandomBytesNeverTouchTheBufferOutsideFmax) {
  Rng rng(31337);
  for (std::uint32_t fmax : {1u, 2u, 7u, 50u}) {
    Splitter s(fmax);
    for (int i = 0; i < 20000; ++i) {
      const Bytes one(1, rng.Below(9) == 0 ? 0 : rng.Byte());
      for (const Event& e : s.Feed(one)) {
        if (e.result == TPP_LINK_STREAM_FRAME) {
          EXPECT_GE(e.frame.size(), 1u);
          EXPECT_LE(e.frame.size(), fmax);
        }
      }
      EXPECT_LE(s.decoder().frame_len, fmax);
    }
  }
}

TEST(Stream, BadArguments) {
  tpp_link_decoder d = {};
  std::uint8_t buf[4] = {};
  std::uint32_t r = 0;
  EXPECT_EQ(tpp_link_cobs_stream_push(nullptr, buf, 4, 1, &r), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_stream_push(&d, buf, 4, 1, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_stream_push(&d, nullptr, 4, 1, &r), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cobs_stream_push(&d, nullptr, 0, 0, &r), TPP_LINK_OK);
  EXPECT_EQ(r, TPP_LINK_STREAM_EMPTY);
}

}  // namespace
