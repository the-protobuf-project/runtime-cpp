// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/fixture/fwtest/v1/lamp.types.hpp lamp.types.hpp: the messages
 * of lamp.proto and their protobuf codecs, BY HAND (the generated lamp.service.hpp
 * includes this file: c_include of gen.sh). Only what the tests need: a bool or a small
 * number in field 1, and the bytes of Echo. No nanopb, no heap. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_FIXTURE_LAMP_TYPES_HPP_
#define TPP_FIRMWARE_TESTS_FIXTURE_LAMP_TYPES_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include <tpp/link.hpp>

namespace fwtest::v1 {
/// The request of Switch.
struct SwitchRequest {
  bool on = false;  ///< On, or off.
};
/// The request of Get: no fields.
struct GetRequest {};
/// The request of Dim.
struct DimRequest {
  std::uint32_t percent = 0;  ///< The brightness, 0 to 100.
};
/// The state of the lamp.
struct State {
  bool on = false;  ///< Whether the lamp is on.
};
/// The request and the reply of Echo: at most 64 bytes in this test type, whatever the
/// proto bound says, so that a test can send a payload that is too long.
struct EchoRequest {
  std::uint8_t data[64] = {};  ///< The bytes.
  std::uint8_t size = 0;       ///< How many.
};
}  // namespace fwtest::v1

namespace fwtest::v1::wire {
/// Encodes field 1 as a varint into out; the size, or BufferTooSmall.
inline tpp::link::Result<std::size_t> Varint1(std::uint32_t v, std::span<std::byte> out) {
  if (v >= 0x80u || out.size() < 2) {
    return tpp::link::Status::BufferTooSmall;  // the tests use values below 128
  }
  out[0] = std::byte{0x08};
  out[1] = std::byte(v);
  return std::size_t{2};
}
/// Decodes a message that is empty or has field 1 as a varint below 128; InvalidArgument
/// for anything else.
inline tpp::link::Result<std::uint32_t> Read1(std::span<const std::byte> in) {
  if (in.empty()) {
    return std::uint32_t{0};
  }
  if (in.size() != 2 || in[0] != std::byte{0x08} ||
      (std::to_integer<unsigned>(in[1]) & 0x80u) != 0) {
    return tpp::link::Status::InvalidArgument;
  }
  return std::uint32_t{std::to_integer<std::uint32_t>(in[1])};
}
}  // namespace fwtest::v1::wire

/// The codec of SwitchRequest.
template <> struct tpp::link::CodecFor<fwtest::v1::SwitchRequest> {
  /// Encodes v.
  static Result<std::size_t> encode(const fwtest::v1::SwitchRequest& v,
                                    std::span<std::byte> out) {
    return fwtest::v1::wire::Varint1(v.on ? 1u : 0u, out);
  }
  /// Decodes a SwitchRequest.
  static Result<fwtest::v1::SwitchRequest> decode(std::span<const std::byte> in) {
    const auto r = fwtest::v1::wire::Read1(in);
    return r ? Result<fwtest::v1::SwitchRequest>(
                   fwtest::v1::SwitchRequest{r.value() != 0})
             : Result<fwtest::v1::SwitchRequest>(r.status());
  }
};
/// The codec of State.
template <> struct tpp::link::CodecFor<fwtest::v1::State> {
  /// Encodes v.
  static Result<std::size_t> encode(const fwtest::v1::State& v,
                                    std::span<std::byte> out) {
    return fwtest::v1::wire::Varint1(v.on ? 1u : 0u, out);
  }
  /// Decodes a State.
  static Result<fwtest::v1::State> decode(std::span<const std::byte> in) {
    const auto r = fwtest::v1::wire::Read1(in);
    return r ? Result<fwtest::v1::State>(fwtest::v1::State{r.value() != 0})
             : Result<fwtest::v1::State>(r.status());
  }
};
/// The codec of DimRequest.
template <> struct tpp::link::CodecFor<fwtest::v1::DimRequest> {
  /// Encodes v.
  static Result<std::size_t> encode(const fwtest::v1::DimRequest& v,
                                    std::span<std::byte> out) {
    return fwtest::v1::wire::Varint1(v.percent, out);
  }
  /// Decodes a DimRequest.
  static Result<fwtest::v1::DimRequest> decode(std::span<const std::byte> in) {
    const auto r = fwtest::v1::wire::Read1(in);
    return r ? Result<fwtest::v1::DimRequest>(fwtest::v1::DimRequest{r.value()})
             : Result<fwtest::v1::DimRequest>(r.status());
  }
};
/// The codec of GetRequest.
template <> struct tpp::link::CodecFor<fwtest::v1::GetRequest> {
  /// Encodes v: nothing.
  static Result<std::size_t> encode(const fwtest::v1::GetRequest&, std::span<std::byte>) {
    return std::size_t{0};
  }
  /// Decodes a GetRequest: the bytes must be empty.
  static Result<fwtest::v1::GetRequest> decode(std::span<const std::byte> in) {
    return in.empty() ? Result<fwtest::v1::GetRequest>(fwtest::v1::GetRequest{})
                      : Result<fwtest::v1::GetRequest>(Status::InvalidArgument);
  }
};
/// The codec of EchoRequest: field 1, wire type 2 (a length and the bytes), the length
/// below 128.
template <> struct tpp::link::CodecFor<fwtest::v1::EchoRequest> {
  /// Encodes v; BufferTooSmall when out is too small (the link then answers TooLarge).
  static Result<std::size_t> encode(const fwtest::v1::EchoRequest& v,
                                    std::span<std::byte> out) {
    if (out.size() < std::size_t{2} + v.size) {
      return Status::BufferTooSmall;
    }
    out[0] = std::byte{0x0A};
    out[1] = std::byte(v.size);
    if (v.size != 0) {
      std::memcpy(out.data() + 2, v.data, v.size);
    }
    return std::size_t{2} + v.size;
  }
  /// Decodes an EchoRequest; InvalidArgument for bytes that are not one.
  static Result<fwtest::v1::EchoRequest> decode(std::span<const std::byte> in) {
    fwtest::v1::EchoRequest v;
    if (in.empty()) {
      return v;
    }
    const std::size_t n = in.size() >= 2 ? std::to_integer<std::size_t>(in[1]) : 0;
    if (in[0] != std::byte{0x0A} || in.size() != n + 2 || n > sizeof v.data) {
      return Status::InvalidArgument;
    }
    std::memcpy(v.data, in.data() + 2, n);
    v.size = static_cast<std::uint8_t>(n);
    return v;
  }
};

#endif  // TPP_FIRMWARE_TESTS_FIXTURE_LAMP_TYPES_HPP_
