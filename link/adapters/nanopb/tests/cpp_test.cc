// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/cpp_test.cc The C++ side of the adapter:
 * CodecFor<Msg> over nanopb, with the messages of adapter_test.proto and of the starter.
 * @ingroup link_nanopb */
#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <span>
#include <string_view>

#include "acme/thermo/v1/thermo.pb.h"
#include "adapter_test.pb.h"
#include "tpp/link/nanopb.hpp"
#include "vectors.h"

namespace {
namespace nb = tpp::link::nanopb;
using tpp::link::Status;
using Sample = tpp_adapter_test_Sample;
using Inner = tpp_adapter_test_Inner;
using Replay = acme_thermo_v1_ReplayReadingsRequest;
using Publish = acme_thermo_v1_PublishReadingRequest;
}  // namespace

TPP_LINK_NANOPB_CODEC_FOR(Sample, tpp_adapter_test_Sample, SAMPLE_MAX_SIZE);
TPP_LINK_NANOPB_CODEC_FOR(tpp_adapter_test_Nothing, tpp_adapter_test_Nothing,
                          NOTHING_MAX_SIZE);
TPP_LINK_NANOPB_CODEC_FOR(Replay, acme_thermo_v1_ReplayReadingsRequest,
                          REPLAY_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_CODEC_FOR(Publish, acme_thermo_v1_PublishReadingRequest,
                          PUBLISH_MAX_SIZE);
// A codec with a bound that a message of the proto can exceed, made by hand: Inner is at
// most 8 bytes, the bound says 3.
template <>
struct tpp::link::CodecFor<Inner> : nb::Codec<Inner, tpp_adapter_test_Inner_fields, 3> {};

namespace {
using tpp::link::CodecFor;

static_assert(tpp::link::HasCodec<Sample> && tpp::link::HasCodec<Replay> &&
              tpp::link::HasCodec<Inner>);
static_assert(CodecFor<Sample>::kMaxSize == SAMPLE_MAX_SIZE &&
              CodecFor<tpp_adapter_test_Nothing>::kMaxSize == 0);
static_assert(nb::Codec<Sample, tpp_adapter_test_Sample_fields>::kMaxSize ==
              nb::kUnbounded);

// The Sample of tests/vector.txtpb.
Sample vector_sample() {
  Sample m = tpp_adapter_test_Sample_init_zero;
  m.id = 300;
  m.stamp = -2;
  m.offset = -3;
  m.ratio = 1.5f;
  std::strcpy(m.name, "thermo");
  m.data.size = 3;
  m.data.bytes[0] = 1;
  m.data.bytes[1] = 2;
  m.data.bytes[2] = 0xff;
  m.values_count = 4;
  m.values[0] = 1;
  m.values[1] = 2;
  m.values[2] = 3;
  m.values[3] = -1;
  m.has_inner = true;
  m.inner.delta = -7;
  m.inner.on = true;
  m.items_count = 2;
  m.items[0].delta = 1;
  m.items[1].on = true;
  m.mode = tpp_adapter_test_Mode_MODE_SLOW;
  return m;
}

/// The bytes of b in lowercase hex.
std::string hex(std::span<const std::byte> b) {
  static const char d[] = "0123456789abcdef";
  std::string s;
  for (const auto c : b) {
    s += d[static_cast<unsigned>(c) >> 4];
    s += d[static_cast<unsigned>(c) & 15u];
  }
  return s;
}

/// The bytes of s.
std::span<const std::byte> bytes(std::string_view s) {
  return std::as_bytes(std::span{s.data(), s.size()});
}

TEST(NanopbCodec, RoundTripEqualsNanopbAloneAndProtoc) {
  const Sample m = vector_sample();
  std::array<std::byte, SAMPLE_MAX_SIZE> out{}, alone{};
  const auto n = CodecFor<Sample>::encode(m, out);
  ASSERT_TRUE(n.ok());
  pb_ostream_t os =
      pb_ostream_from_buffer(reinterpret_cast<pb_byte_t*>(alone.data()), alone.size());
  ASSERT_TRUE(pb_encode(&os, tpp_adapter_test_Sample_fields, &m));
  ASSERT_EQ(os.bytes_written, n.value());
  EXPECT_EQ(hex({out.data(), n.value()}), hex({alone.data(), n.value()}));
  EXPECT_EQ(hex({out.data(), n.value()}), VECTOR_HEX);
  const auto back = CodecFor<Sample>::decode({out.data(), n.value()});
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(back.value().id, 300u);
  EXPECT_STREQ(back.value().name, "thermo");
  EXPECT_EQ(back.value().values_count, 4u);
  EXPECT_EQ(back.value().items[1].on, true);
  EXPECT_EQ(back.value().mode, tpp_adapter_test_Mode_MODE_SLOW);
}

TEST(NanopbCodec, BufferOneByteShortIsBufferTooSmall) {
  const Sample m = vector_sample();
  std::array<std::byte, SAMPLE_MAX_SIZE + 4> out{};
  const auto n = CodecFor<Sample>::encode(m, out);
  ASSERT_TRUE(n.ok());
  EXPECT_TRUE(CodecFor<Sample>::encode(m, std::span{out}.first(n.value())).ok());
  EXPECT_EQ(CodecFor<Sample>::encode(m, std::span{out}.first(n.value() - 1)).status(),
            Status::BufferTooSmall);
  EXPECT_EQ(CodecFor<Sample>::encode(m, std::span<std::byte>{}).status(),
            Status::BufferTooSmall);
}

TEST(NanopbCodec, EncodeStopsAtTheBound) {
  Replay r = acme_thermo_v1_ReplayReadingsRequest_init_zero;
  std::array<std::byte, 32> out;
  out.fill(std::byte{0xa5});
  r.count = 60;
  const auto ok = CodecFor<Replay>::encode(r, out);
  ASSERT_TRUE(ok.ok());
  EXPECT_EQ(ok.value(), 2u);
  r.count = 1000000;  // outside 1..60: four bytes against the bound 2
  out.fill(std::byte{0xa5});
  EXPECT_EQ(CodecFor<Replay>::encode(r, out).status(), Status::BufferTooSmall);
  for (std::size_t i = REPLAY_REQUEST_MAX_SIZE; i < out.size(); i++) {
    EXPECT_EQ(out[i], std::byte{0xa5});
  }
  Inner in = tpp_adapter_test_Inner_init_zero;
  in.delta = 1000;
  in.on = true;
  out.fill(std::byte{0xa5});
  EXPECT_EQ(CodecFor<Inner>::encode(in, out).status(), Status::BufferTooSmall);
  for (std::size_t i = 3; i < out.size(); i++) {
    EXPECT_EQ(out[i], std::byte{0xa5});
  }
}

TEST(NanopbCodec, BadBytesAreInvalidArgument) {
  using namespace std::string_view_literals;
  const std::string_view bad[] = {
      "\x08\x80"sv,  // a cut varint
      "\x2a\x05"
      "ab"sv,  // a length past the end
      "\x2a\x14"
      "aaaaaaaaaaaaaaaaaaaa"sv,                              // a string above its array
      "\x32\x09\x01\x02\x03\x04\x05\x06\x07\x08\x09"sv,      // bytes above their array
      "\x3a\x06\x01\x02\x03\x04\x05\x06"sv,                  // six values for five
      "\x4a\x02\x08\x02\x4a\x02\x08\x02\x4a\x02\x08\x02"sv,  // three items for two
      "\x0a\x00"sv,                                          // the wrong wire type
  };
  for (const auto s : bad) {
    EXPECT_EQ(CodecFor<Sample>::decode(bytes(s)).status(), Status::InvalidArgument)
        << hex(bytes(s));
  }
  const auto good = CodecFor<Sample>::decode(
      bytes("\x78\x05\x08\x07"sv));  // an unknown field is skipped
  ASSERT_TRUE(good.ok());
  EXPECT_EQ(good.value().id, 7u);
  EXPECT_TRUE(CodecFor<Sample>::decode({}).ok());
}

TEST(NanopbCodec, StringWithoutNulIsInvalidArgument) {
  Sample m = vector_sample();
  std::memset(m.name, 'x', sizeof m.name);
  std::array<std::byte, std::size_t{SAMPLE_MAX_SIZE} * 2> out{};
  EXPECT_EQ(CodecFor<Sample>::encode(m, out).status(), Status::InvalidArgument);
}

TEST(NanopbCodec, NothingNeedsNoBuffer) {
  const auto n = CodecFor<tpp_adapter_test_Nothing>::encode({}, std::span<std::byte>{});
  ASSERT_TRUE(n.ok());
  EXPECT_EQ(n.value(), 0u);
  EXPECT_TRUE(CodecFor<tpp_adapter_test_Nothing>::decode({}).ok());
}

TEST(NanopbCodec, StarterMessagesRoundTrip) {
  Publish p = acme_thermo_v1_PublishReadingRequest_init_zero;
  p.has_reading = true;
  p.reading.centi_celsius = -40;
  p.reading.has_uptime = true;
  p.reading.uptime.seconds = 5;
  p.reading.uptime.nanos = 250000000;
  std::array<std::byte, PUBLISH_MAX_SIZE> out{};
  const auto n = CodecFor<Publish>::encode(p, out);
  ASSERT_TRUE(n.ok());
  const auto back = CodecFor<Publish>::decode({out.data(), n.value()});
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(back.value().reading.centi_celsius, -40);
  EXPECT_EQ(back.value().reading.uptime.nanos, 250000000);
}
}  // namespace
