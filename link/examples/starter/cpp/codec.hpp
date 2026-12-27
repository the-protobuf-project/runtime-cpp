// The protobuf wire format of the starter's messages, by hand, as CodecFor<T> of the C++ layer (no nanopb, no heap, no exceptions). It writes what proto3 writes and
// what ../pbc.c of the C starter writes, byte for byte: a scalar that is 0 is left out, a nested message is always written. It reads as pbc.c reads: fields that are
// not in the message and fields of another wire type are skipped, fixed32 and fixed64 too, and only a cut or impossible encoding is InvalidArgument.
#ifndef STARTER_CPP_CODEC_HPP_
#define STARTER_CPP_CODEC_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include <tpp/link.hpp>

#include "acme/thermo/v1/thermo.pb.h"

namespace starter::wire {

using namespace acme::thermo::v1;
using google::protobuf::Duration;  ///< The Duration of the messages.

/// The longest nested message that Out writes: its length takes one byte, so that nothing is moved or buffered. Every message of the starter is far below it.
inline constexpr std::size_t kNestedMax = 127;

/// The output side: the caller's buffer, the bytes written so far, and whether everything fit.
struct Out {
  std::span<std::byte> b;  ///< The buffer.
  std::size_t n = 0;       ///< Bytes written.
  bool ok = true;          ///< False once a byte did not fit or a nested message was too long.
  /// One byte.
  void Put(unsigned v) { if (n < b.size()) b[n++] = static_cast<std::byte>(v); else ok = false; }
  /// A varint of at most ten bytes.
  void Varint(std::uint64_t v) { for (; v >= 0x80; v >>= 7) Put(static_cast<unsigned>(v | 0x80)); Put(static_cast<unsigned>(v)); }
  /// A field of wire type 0, left out when v is 0 (proto3).
  void Scalar(unsigned num, std::uint64_t v) { if (v != 0) { Put(num << 3); Varint(v); } }
  /// A field of wire type 2 that holds the message m, always written; it is at most kNestedMax bytes.
  template <class M> void Message(unsigned num, const M& m) {
    Put(num << 3 | 2);
    const std::size_t at = n;
    Put(0);
    Encode(*this, m);
    if (!ok) return;
    if (n - at - 1 > kNestedMax) ok = false; else b[at] = static_cast<std::byte>(n - at - 1);
  }
};

/// The input side: calls f(number, wire type, varint, bytes) for each field and says whether the encoding was well formed. f returns false for a field that is bad.
template <class F> bool Fields(std::span<const std::byte> in, const F& f) {
  const auto varint = [&in](std::uint64_t& v) {
    v = 0;
    for (unsigned s = 0; !in.empty() && s < 70; s += 7) {
      const auto c = static_cast<unsigned>(in[0]);
      in = in.subspan(1);
      v |= static_cast<std::uint64_t>(c & 0x7f) << s;
      if (!(c & 0x80)) return true;
    }
    return false;  // cut off, or longer than ten bytes
  };
  while (!in.empty()) {
    std::uint64_t key = 0, v = 0;
    if (!varint(key)) return false;
    const auto wire = static_cast<unsigned>(key & 7);
    const auto fixed = wire == 1 ? 8u : wire == 5 ? 4u : 0u;  // no field of the starter has them: skipped
    if (fixed != 0) { if (fixed > in.size()) return false; in = in.subspan(fixed); continue; }
    if ((wire != 0 && wire != 2) || !varint(v)) return false;
    std::span<const std::byte> payload;
    if (wire == 2) {
      if (v > in.size()) return false;
      const auto n = static_cast<std::size_t>(v);  // 32 bits on the board
      payload = in.first(n);
      in = in.subspan(n);
    }
    if (!f(static_cast<unsigned>(key >> 3), wire, v, payload)) return false;
  }
  return true;
}

/// Zigzag of a sint32.
constexpr std::uint64_t Zig(std::int32_t v) { return static_cast<std::uint32_t>(v) << 1 ^ static_cast<std::uint32_t>(v >> 31); }
/// The inverse of Zig.
constexpr std::int32_t Unzig(std::uint64_t v) { const auto u = static_cast<std::uint32_t>(v); return static_cast<std::int32_t>((u >> 1) ^ (0u - (u & 1u))); }
/// An int32 as a varint is sign-extended to 64 bits.
constexpr std::uint64_t Wide(std::int32_t v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }
/// A varint read back as an int32 keeps the low 32 bits.
constexpr std::int32_t Narrow(std::uint64_t v) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(v)); }

/// Encodes Duration.
inline void Encode(Out& o, const Duration& d) { o.Scalar(1, static_cast<std::uint64_t>(d.seconds)); o.Scalar(2, Wide(d.nanos)); }
/// Encodes Reading.
inline void Encode(Out& o, const Reading& m) { o.Scalar(1, Zig(m.centi_celsius)); o.Message(2, m.uptime); }
/// Encodes PublishReadingRequest.
inline void Encode(Out& o, const PublishReadingRequest& m) { o.Message(1, m.reading); }
/// Encodes ConfigureReportingRequest.
inline void Encode(Out& o, const ConfigureReportingRequest& m) { o.Message(1, m.interval); }
/// Encodes ConfigureReportingResponse.
inline void Encode(Out& o, const ConfigureReportingResponse& m) { o.Message(1, m.interval); }
/// Encodes ReplayReadingsRequest.
inline void Encode(Out& o, const ReplayReadingsRequest& m) { o.Scalar(1, Wide(m.count)); }
/// Encodes ReplayReadingsResponse.
inline void Encode(Out& o, const ReplayReadingsResponse& m) { o.Message(1, m.reading); }

/// Decodes Duration.
inline bool Decode(std::span<const std::byte> in, Duration& d) {
  return Fields(in, [&d](unsigned num, unsigned wire, std::uint64_t v, std::span<const std::byte>) {
    if (num == 1 && wire == 0) d.seconds = static_cast<std::int64_t>(v); else if (num == 2 && wire == 0) d.nanos = Narrow(v);
    return true;
  });
}
/// Decodes Reading.
inline bool Decode(std::span<const std::byte> in, Reading& m) {
  return Fields(in, [&m](unsigned num, unsigned wire, std::uint64_t v, std::span<const std::byte> bytes) {
    if (num == 1 && wire == 0) m.centi_celsius = Unzig(v); else if (num == 2 && wire == 2) return Decode(bytes, m.uptime);
    return true;
  });
}
/// Decodes a message that has one nested message as field 1: PublishReadingRequest, ConfigureReportingRequest, ConfigureReportingResponse, ReplayReadingsResponse.
template <class M, class Member> bool DecodeOne(std::span<const std::byte> in, M& m, Member M::* member) {
  return Fields(in, [&m, member](unsigned num, unsigned wire, std::uint64_t, std::span<const std::byte> bytes) { return num == 1 && wire == 2 ? Decode(bytes, m.*member) : true; });
}
/// Decodes PublishReadingRequest.
inline bool Decode(std::span<const std::byte> in, PublishReadingRequest& m) { return DecodeOne(in, m, &PublishReadingRequest::reading); }
/// Decodes ConfigureReportingRequest.
inline bool Decode(std::span<const std::byte> in, ConfigureReportingRequest& m) { return DecodeOne(in, m, &ConfigureReportingRequest::interval); }
/// Decodes ConfigureReportingResponse.
inline bool Decode(std::span<const std::byte> in, ConfigureReportingResponse& m) { return DecodeOne(in, m, &ConfigureReportingResponse::interval); }
/// Decodes ReplayReadingsResponse.
inline bool Decode(std::span<const std::byte> in, ReplayReadingsResponse& m) { return DecodeOne(in, m, &ReplayReadingsResponse::reading); }
/// Decodes ReplayReadingsRequest.
inline bool Decode(std::span<const std::byte> in, ReplayReadingsRequest& m) {
  return Fields(in, [&m](unsigned num, unsigned wire, std::uint64_t v, std::span<const std::byte>) { if (num == 1 && wire == 0) m.count = Narrow(v); return true; });
}

/// The codec of T from Encode and Decode: encodes into the caller's buffer (BufferTooSmall when it is full), decodes (InvalidArgument for bad bytes).
template <class T> struct WireCodec {
  /// Encodes v into out.
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    Out o{out};
    Encode(o, v);
    return o.ok ? tpp::link::Result<std::size_t>(o.n) : tpp::link::Result<std::size_t>(tpp::link::Status::BufferTooSmall);
  }
  /// Decodes a T.
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    T v{};
    return Decode(in, v) ? tpp::link::Result<T>(v) : tpp::link::Result<T>(tpp::link::Status::InvalidArgument);
  }
};

}  // namespace starter::wire

/// The codec of PublishReadingRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::PublishReadingRequest> : starter::wire::WireCodec<acme::thermo::v1::PublishReadingRequest> {};
/// The codec of ConfigureReportingRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingRequest> : starter::wire::WireCodec<acme::thermo::v1::ConfigureReportingRequest> {};
/// The codec of ConfigureReportingResponse.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingResponse> : starter::wire::WireCodec<acme::thermo::v1::ConfigureReportingResponse> {};
/// The codec of ReplayReadingsRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsRequest> : starter::wire::WireCodec<acme::thermo::v1::ReplayReadingsRequest> {};
/// The codec of ReplayReadingsResponse.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsResponse> : starter::wire::WireCodec<acme::thermo::v1::ReplayReadingsResponse> {};

#endif  // STARTER_CPP_CODEC_HPP_
