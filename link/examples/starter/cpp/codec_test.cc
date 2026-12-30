// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/codec_test.cc The codecs of the starter's messages
 * over nanopb and the adapter: the bytes protoc writes for them (the vectors below are
 * what protoc --encode wrote for the same messages with every field set, and what the
 * hand-written codec of earlier versions of the starter wrote too), the bytes of a
 * message with zero fields and of a nested message that is present or absent (proto3 in
 * nanopb: the has_ flag), what is read and what is refused, and the bound of the proto.
 * The vectors are literals: no second codec is compiled. @ingroup link_examples */
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include <gtest/gtest.h>

#include "payload.hpp"

namespace {

using namespace acme::thermo::v1;
using tpp::link::CodecFor;
using tpp::link::Status;

/// The bytes of a list of numbers.
std::vector<std::byte> Bytes(std::initializer_list<unsigned> v) {
  std::vector<std::byte> out;
  for (const unsigned b : v) {
    out.push_back(static_cast<std::byte>(b));
  }
  return out;
}

/// The encoding of v, which must fit 64 bytes.
template <class T> std::vector<std::byte> Encoded(const T& v) {
  std::array<std::byte, 64> buf{};
  const auto n = CodecFor<T>::encode(v, buf);
  EXPECT_TRUE(n.ok());
  return {buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n.value_or(0))};
}

/// A Reading with its uptime present.
Reading ReadingOf(std::int32_t centi, google_protobuf_Duration up) {
  return {.centi_celsius = centi, .has_uptime = true, .uptime = up};
}

TEST(StarterCodec, WritesWhatProtocWrites) {
  const PublishReadingRequest pub{
      .has_reading = true,
      .reading = ReadingOf(1001, {.seconds = 3, .nanos = 502000000})};
  EXPECT_EQ(Encoded(pub), Bytes({0x0a, 0x0d, 0x08, 0xd2, 0x0f, 0x12, 0x08, 0x08, 0x03,
                                 0x10, 0x80, 0xd3, 0xaf, 0xef, 0x01}));
  const PublishReadingRequest neg{
      .has_reading = true,
      .reading = ReadingOf(-5000, {.seconds = 4294967296, .nanos = 1})};
  EXPECT_EQ(Encoded(neg), Bytes({0x0a, 0x0d, 0x08, 0x8f, 0x4e, 0x12, 0x08, 0x08, 0x80,
                                 0x80, 0x80, 0x80, 0x10, 0x10, 0x01}));
  EXPECT_EQ(Encoded(ConfigureReportingRequest{
                .has_interval = true, .interval = {.seconds = 61, .nanos = 500000000}}),
            Bytes({0x0a, 0x08, 0x08, 0x3d, 0x10, 0x80, 0xca, 0xb5, 0xee, 0x01}));
  EXPECT_EQ(Encoded(ConfigureReportingRequest{.has_interval = true,
                                              .interval = {.nanos = 100000000}}),
            Bytes({0x0a, 0x05, 0x10, 0x80, 0xc2, 0xd7, 0x2f}));
  EXPECT_EQ(Encoded(ReplayReadingsRequest{.count = 60}), Bytes({0x08, 0x3c}));
}

TEST(StarterCodec, LeavesOutAScalarThatIsZeroAndAnAbsentMessage) {
  EXPECT_TRUE(Encoded(ReplayReadingsRequest{}).empty());
  EXPECT_TRUE(Encoded(PublishReadingRequest{})
                  .empty());  // no has_reading: nothing (the devices set it, so that a
                              // reading is always written)
  EXPECT_EQ(Encoded(PublishReadingRequest{.has_reading = true}), Bytes({0x0a, 0x00}));
  EXPECT_EQ(Encoded(PublishReadingRequest{.has_reading = true,
                                          .reading = {.has_uptime = true}}),
            Bytes({0x0a, 0x02, 0x12, 0x00}));
  EXPECT_EQ(Encoded(ConfigureReportingResponse{.has_interval = true}),
            Bytes({0x0a, 0x00}));
}

TEST(StarterCodec, ReadsWhatItWrites) {
  const ReplayReadingsResponse in{
      .has_reading = true, .reading = ReadingOf(-4999, {.seconds = 7, .nanos = 5000000})};
  const auto back = CodecFor<ReplayReadingsResponse>::decode(Encoded(in));
  ASSERT_TRUE(back.ok());
  EXPECT_TRUE(back.value().has_reading && back.value().reading.has_uptime);
  EXPECT_EQ(back.value().reading.centi_celsius, -4999);
  EXPECT_EQ(back.value().reading.uptime.seconds, 7);
  EXPECT_EQ(back.value().reading.uptime.nanos, 5000000);
  const auto count = CodecFor<ReplayReadingsRequest>::decode(
      Bytes({0x08, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01}));
  ASSERT_TRUE(count.ok());
  EXPECT_EQ(count.value().count, -1);
  const auto empty = CodecFor<ConfigureReportingRequest>::decode(Bytes(
      {}));  // no interval on the wire: has_interval is false and the Duration is zero
  ASSERT_TRUE(empty.ok());
  EXPECT_FALSE(empty.value().has_interval);
  EXPECT_EQ(starter::DurationMs(empty.value().interval), 0U);
}

TEST(StarterCodec, SkipsWhatItDoesNotKnow) {
  // field 9 (a varint), field 10 (bytes), a fixed32 and a fixed64 around count = 5
  const auto in = Bytes({0x48, 0x01, 0x52, 0x02, 0xaa, 0xbb, 0x5d, 1, 2, 3,    4,
                         0x61, 1,    2,    3,    4,    5,    6,    7, 8, 0x08, 0x05});
  const auto out = CodecFor<ReplayReadingsRequest>::decode(in);
  ASSERT_TRUE(out.ok());
  EXPECT_EQ(out.value().count, 5);
}

TEST(StarterCodec, RefusesWhatIsNotAMessage) {
  // a cut varint, a length past the end, a group, a fixed32 or fixed64 that is cut, a
  // field of the table with another wire type (the hand-written codec of earlier versions
  // skipped it)
  for (const auto& bad :
       {Bytes({0x08}), Bytes({0x08, 0x80}), Bytes({0x0a, 0x05, 0x08}), Bytes({0x0b}),
        Bytes({0x0c}), Bytes({0x5d, 1, 2}), Bytes({0x61, 1, 2, 3}), Bytes({0x07}),
        Bytes({0x0a, 0x01, 0x07})}) {
    EXPECT_EQ(CodecFor<ReplayReadingsRequest>::decode(bad).status(),
              Status::InvalidArgument);
  }
  // a nested message that is cut is bad, though the outer length is right: a Duration of
  // this field ends in the middle of a varint
  EXPECT_EQ(CodecFor<ConfigureReportingRequest>::decode(Bytes({0x0a, 0x02, 0x10, 0x80}))
                .status(),
            Status::InvalidArgument);
  // eleven bytes with the top bit set are no varint
  EXPECT_EQ(
      CodecFor<ReplayReadingsRequest>::decode(
          Bytes({0x08, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01}))
          .status(),
      Status::InvalidArgument);
}

TEST(StarterCodec, SaysWhenTheBufferIsTooSmall) {
  const PublishReadingRequest pub{
      .has_reading = true,
      .reading = ReadingOf(1001, {.seconds = 3, .nanos = 502000000})};
  const std::size_t need = Encoded(pub).size();
  std::array<std::byte, 64> buf{};
  for (std::size_t n = 0; n < need; ++n) {
    EXPECT_EQ(
        CodecFor<PublishReadingRequest>::encode(pub, std::span<std::byte>(buf).first(n))
            .status(),
        Status::BufferTooSmall)
        << n;
  }
  EXPECT_TRUE(
      CodecFor<PublishReadingRequest>::encode(pub, std::span<std::byte>(buf).first(need))
          .ok());
}

TEST(StarterCodec, NeverWritesMoreThanTheBoundOfTheProto) {
  // count = -1 is outside 1..60 and takes ten bytes where the generated bound is 2:
  // refused with a buffer that would hold it, and the bound is what the generated header
  // says
  std::array<std::byte, 64> buf{};
  EXPECT_EQ(
      CodecFor<ReplayReadingsRequest>::encode(ReplayReadingsRequest{.count = -1}, buf)
          .status(),
      Status::BufferTooSmall);
  EXPECT_EQ(CodecFor<PublishReadingRequest>::kMaxSize,
            acme::thermo::v1::link::kPublishReadingRequestMaxSize);
  EXPECT_EQ(CodecFor<ReplayReadingsRequest>::kMaxSize,
            acme::thermo::v1::link::kReplayReadingsRequestMaxSize);
}

}  // namespace
