// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/thermo_codec.hpp The thermometer of api.md section 1.2: its
 * two messages and their hand-written protobuf codecs (no generator is used).
 * @ingroup link_tests */
#ifndef TPP_TESTS_CPP_THERMO_CODEC_HPP_
#define TPP_TESTS_CPP_THERMO_CODEC_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.hpp"

/// A temperature reading: hundredths of a degree and the uptime.
struct Reading {
  std::int32_t centi_c;    ///< Hundredths of a degree Celsius.
  std::uint32_t uptime_s;  ///< Seconds since boot.
};

/// The reporting interval in milliseconds.
struct Interval {
  std::uint32_t ms;  ///< Milliseconds.
};

/// The digest of the name table, by hand: any constant that both sides share.
inline constexpr std::uint32_t kNamesDigest = 0x5EEDu;
/// The digest of the payload schemas, by hand.
inline constexpr std::uint32_t kSchemaDigest = 0xC0DEu;

namespace thermo {

/// Appends a varint at p (room for 5 bytes); returns the new end.
inline std::byte* put(std::byte* p, std::uint32_t v) {
  while (v >= 0x80u) {
    *p++ = static_cast<std::byte>((v & 0x7Fu) | 0x80u), v >>= 7;
  }
  *p++ = static_cast<std::byte>(v);
  return p;
}

/// Reads a varint at in[i]; false when it is cut off or longer than 5 bytes.
inline bool get(std::span<const std::byte> in, std::size_t& i, std::uint32_t& v) {
  v = 0;
  for (unsigned shift = 0; shift < 35 && i < in.size(); shift += 7) {
    const auto b = static_cast<std::uint32_t>(in[i++]);
    v |= (b & 0x7Fu) << shift;
    if ((b & 0x80u) == 0) {
      return true;
    }
  }
  return false;
}

}  // namespace thermo

/// The codec of Reading: field 1 zigzag varint, field 2 varint.
template <> struct tpp::link::CodecFor<Reading> {
  /// Encodes r into out; BufferTooSmall when 12 bytes do not fit.
  static Result<std::size_t> encode(const Reading& r, std::span<std::byte> out) {
    if (out.size() < 12) {
      return Status::BufferTooSmall;
    }
    std::byte* p = out.data();
    *p++ = std::byte{0x08};
    p = thermo::put(p, (static_cast<std::uint32_t>(r.centi_c) << 1) ^
                           static_cast<std::uint32_t>(r.centi_c >> 31));
    *p++ = std::byte{0x10};
    p = thermo::put(p, r.uptime_s);
    return static_cast<std::size_t>(p - out.data());
  }
  /// Decodes a Reading; InvalidArgument for anything else.
  static Result<Reading> decode(std::span<const std::byte> in) {
    std::size_t i = 1;
    std::uint32_t z = 0, up = 0;
    if (in.size() < 4 || in[0] != std::byte{0x08} || !thermo::get(in, i, z) ||
        i >= in.size() || in[i] != std::byte{0x10}) {
      return Status::InvalidArgument;
    }
    ++i;
    if (!thermo::get(in, i, up) || i != in.size()) {
      return Status::InvalidArgument;
    }
    return Reading{static_cast<std::int32_t>((z >> 1) ^ (~(z & 1u) + 1u)), up};
  }
};

/// The codec of Interval: field 1 varint.
template <> struct tpp::link::CodecFor<Interval> {
  /// Encodes v into out; BufferTooSmall when 6 bytes do not fit.
  static Result<std::size_t> encode(const Interval& v, std::span<std::byte> out) {
    if (out.size() < 6) {
      return Status::BufferTooSmall;
    }
    out[0] = std::byte{0x08};
    return static_cast<std::size_t>(thermo::put(out.data() + 1, v.ms) - out.data());
  }
  /// Decodes an Interval; InvalidArgument for anything else.
  static Result<Interval> decode(std::span<const std::byte> in) {
    std::size_t i = 1;
    std::uint32_t ms = 0;
    if (in.size() < 2 || in[0] != std::byte{0x08} || !thermo::get(in, i, ms) ||
        i != in.size()) {
      return Status::InvalidArgument;
    }
    return Interval{ms};
  }
};

#endif  // TPP_TESTS_CPP_THERMO_CODEC_HPP_
