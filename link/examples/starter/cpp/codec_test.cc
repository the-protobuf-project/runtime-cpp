// The codecs of the starter's messages: the bytes protoc writes for them (the vectors below are what protoc --encode wrote for the same messages with every field set),
// the bytes of a message with zero fields (a scalar left out, a nested message always written, as ../pbc.c writes them), and what is read and what is refused.
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include <gtest/gtest.h>

#include "codec.hpp"

namespace {

using namespace acme::thermo::v1;
using tpp::link::CodecFor;
using tpp::link::Status;

/// The bytes of a list of numbers.
std::vector<std::byte> Bytes(std::initializer_list<unsigned> v) {
  std::vector<std::byte> out;
  for (const unsigned b : v) out.push_back(static_cast<std::byte>(b));
  return out;
}

/// The encoding of v, which must fit 64 bytes.
template <class T> std::vector<std::byte> Encoded(const T& v) {
  std::array<std::byte, 64> buf{};
  const auto n = CodecFor<T>::encode(v, buf);
  EXPECT_TRUE(n.ok());
  return {buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n.value_or(0))};
}

TEST(StarterCodec, WritesWhatProtocWrites) {
  const PublishReadingRequest pub{.reading = {.centi_celsius = 1001, .uptime = {.seconds = 3, .nanos = 502000000}}};
  EXPECT_EQ(Encoded(pub), Bytes({0x0a, 0x0d, 0x08, 0xd2, 0x0f, 0x12, 0x08, 0x08, 0x03, 0x10, 0x80, 0xd3, 0xaf, 0xef, 0x01}));
  const PublishReadingRequest neg{.reading = {.centi_celsius = -5000, .uptime = {.seconds = 4294967296, .nanos = 1}}};
  EXPECT_EQ(Encoded(neg), Bytes({0x0a, 0x0d, 0x08, 0x8f, 0x4e, 0x12, 0x08, 0x08, 0x80, 0x80, 0x80, 0x80, 0x10, 0x10, 0x01}));
  EXPECT_EQ(Encoded(ConfigureReportingRequest{.interval = {.seconds = 61, .nanos = 500000000}}), Bytes({0x0a, 0x08, 0x08, 0x3d, 0x10, 0x80, 0xca, 0xb5, 0xee, 0x01}));
  EXPECT_EQ(Encoded(ConfigureReportingRequest{.interval = {.nanos = 100000000}}), Bytes({0x0a, 0x05, 0x10, 0x80, 0xc2, 0xd7, 0x2f}));
  EXPECT_EQ(Encoded(ReplayReadingsRequest{.count = 60}), Bytes({0x08, 0x3c}));
  EXPECT_EQ(Encoded(ReplayReadingsRequest{.count = -1}), Bytes({0x08, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01}));
}

TEST(StarterCodec, LeavesOutAScalarThatIsZeroAndAlwaysWritesANestedMessage) {
  EXPECT_TRUE(Encoded(ReplayReadingsRequest{}).empty());
  EXPECT_EQ(Encoded(PublishReadingRequest{}), Bytes({0x0a, 0x02, 0x12, 0x00}));
  EXPECT_EQ(Encoded(ConfigureReportingResponse{}), Bytes({0x0a, 0x00}));
}

TEST(StarterCodec, ReadsWhatItWrites) {
  const ReplayReadingsResponse in{.reading = {.centi_celsius = -4999, .uptime = {.seconds = 7, .nanos = 5000000}}};
  const auto back = CodecFor<ReplayReadingsResponse>::decode(Encoded(in));
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(back.value().reading.centi_celsius, -4999);
  EXPECT_EQ(back.value().reading.uptime.seconds, 7);
  EXPECT_EQ(back.value().reading.uptime.nanos, 5000000);
  const auto count = CodecFor<ReplayReadingsRequest>::decode(Encoded(ReplayReadingsRequest{.count = -1}));
  ASSERT_TRUE(count.ok());
  EXPECT_EQ(count.value().count, -1);
}

TEST(StarterCodec, SkipsWhatItDoesNotKnow) {
  // field 9 (a varint), field 10 (bytes), a fixed32 and a fixed64 around count = 5; field 1 as bytes is another wire type than the table's, so it is skipped too
  const auto in = Bytes({0x48, 0x01, 0x52, 0x02, 0xaa, 0xbb, 0x5d, 1, 2, 3, 4, 0x61, 1, 2, 3, 4, 5, 6, 7, 8, 0x0a, 0x01, 0x07, 0x08, 0x05});
  const auto out = CodecFor<ReplayReadingsRequest>::decode(in);
  ASSERT_TRUE(out.ok());
  EXPECT_EQ(out.value().count, 5);
}

TEST(StarterCodec, RefusesWhatIsNotAMessage) {
  for (const auto& bad : {Bytes({0x08}), Bytes({0x08, 0x80}), Bytes({0x0a, 0x05, 0x08}), Bytes({0x0b}), Bytes({0x0c}), Bytes({0x5d, 1, 2}), Bytes({0x61, 1, 2, 3}), Bytes({0x07})}) {
    EXPECT_EQ(CodecFor<ReplayReadingsRequest>::decode(bad).status(), Status::InvalidArgument);
  }
  // a nested message that is cut is bad, though the outer length is right: a Duration of this field ends in the middle of a varint
  EXPECT_EQ(CodecFor<ConfigureReportingRequest>::decode(Bytes({0x0a, 0x02, 0x10, 0x80})).status(), Status::InvalidArgument);
  // ten bytes with the top bit set are no varint
  EXPECT_EQ(CodecFor<ReplayReadingsRequest>::decode(Bytes({0x08, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01})).status(), Status::InvalidArgument);
}

TEST(StarterCodec, SaysWhenTheBufferIsTooSmall) {
  const PublishReadingRequest pub{.reading = {.centi_celsius = 1001, .uptime = {.seconds = 3, .nanos = 502000000}}};
  const std::size_t need = Encoded(pub).size();
  std::array<std::byte, 64> buf{};
  for (std::size_t n = 0; n < need; ++n) EXPECT_EQ(CodecFor<PublishReadingRequest>::encode(pub, std::span<std::byte>(buf).first(n)).status(), Status::BufferTooSmall) << n;
  EXPECT_TRUE(CodecFor<PublishReadingRequest>::encode(pub, std::span<std::byte>(buf).first(need)).ok());
}

}  // namespace
