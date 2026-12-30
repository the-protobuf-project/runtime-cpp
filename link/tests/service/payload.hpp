// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
#pragma once
/** @file link/tests/service/payload.hpp payload.hpp: the messages of the example and their protobuf codecs, by hand, as 12.11 of generator.md lists them (doc comments added). The interface is CodecFor<T> of 13.1; no nanopb. @ingroup link_tests */
#include <cstddef>
#include <cstdint>
#include <span>
#include <tpp/link.hpp>

namespace google::protobuf {
/// google.protobuf.Duration.
struct Duration {
  std::int64_t seconds = 0;  ///< Whole seconds.
  std::int32_t nanos = 0;    ///< The nanoseconds past them.
};
}  // namespace google::protobuf
namespace acme::thermo::v1 {
/// A temperature reading.
struct Reading {
  std::int32_t centi_celsius = 0;     ///< The temperature, in hundredths of a degree Celsius.
  google::protobuf::Duration uptime;  ///< How long the device has been up.
};
/// The request of PublishReading: a topic, so it is the message that travels.
struct PublishReadingRequest {
  Reading reading;  ///< The reading.
};
/// The request of ConfigureReporting.
struct ConfigureReportingRequest {
  google::protobuf::Duration interval;  ///< The reporting interval.
};
/// The response of ConfigureReporting.
struct ConfigureReportingResponse {
  google::protobuf::Duration interval;  ///< The reporting interval.
};
/// The request of ReplayReadings: how many readings.
struct ReplayReadingsRequest {
  std::int32_t count = 0;  ///< How many readings to replay.
};
/// One item of the reply stream of ReplayReadings.
struct ReplayReadingsResponse {
  Reading reading;  ///< The reading.
};
}  // namespace acme::thermo::v1
namespace acme::device::v1 {
/// The request of ReportUptime: no fields.
struct ReportUptimeRequest {};
/// The response of ReportUptime.
struct ReportUptimeResponse {
  google::protobuf::Duration uptime;  ///< How long the device has been up.
};
}  // namespace acme::device::v1

/// A Duration in milliseconds.
inline std::uint64_t millis(const google::protobuf::Duration& d) {
  return std::uint64_t(d.seconds) * 1000u + std::uint32_t(d.nanos) / 1000000u;
}
/// A Duration from milliseconds.
inline google::protobuf::Duration from_ms(std::uint64_t ms) {
  return {.seconds = std::int64_t(ms / 1000), .nanos = std::int32_t(ms % 1000 * 1000000)};
}

namespace wire {  // the protobuf wire format, the little this example needs; a nested message is at most 127 bytes
using namespace acme::thermo::v1;
using namespace acme::device::v1;
using google::protobuf::Duration;  ///< The Duration of the example.
/// The output side of the wire format: the buffer, what was written, and whether it all fit.
struct Out {
  std::span<std::byte> b;  ///< The buffer.
  std::size_t n = 0;       ///< Bytes written.
  bool ok = true;          ///< False once a byte did not fit.
  /// One byte.
  void put(unsigned v) {
    if (n < b.size()) {
      b[n++] = std::byte(v);
    } else {
      ok = false;
    }
  }
  /// A varint.
  void varint(std::uint64_t v) {
    for (; v >= 0x80; v >>= 7) {
      put(unsigned(v | 0x80));
    }
    put(unsigned(v));
  }
  /// A field of wire type 0: its tag and a varint.
  void field(unsigned num, std::uint64_t v) {
    put(num << 3);
    varint(v);
  }
  /// A field of wire type 2 that holds a message of at most 127 bytes.
  template <class M> void message(unsigned num, const M& m) {
    put(num << 3 | 2);
    const std::size_t at = n;
    put(0);
    enc(*this, m);
    if (ok) {
      b[at] = std::byte(n - at - 1);
    }
  }
};
/// The input side of the wire format: the bytes left and whether they were all well formed.
struct In {
  std::span<const std::byte> b;  ///< The bytes left.
  bool ok = true;                ///< False once something did not parse.
  /// A varint: at most ten bytes.
  std::uint64_t varint() {
    for (std::uint64_t v = 0, s = 0; !b.empty() && s < 70; s += 7) {
      const unsigned c = unsigned(b[0]);
      b = b.subspan(1);
      v |= std::uint64_t(c & 0x7f) << s;
      if (!(c & 0x80)) {
        return v;
      }
    }
    ok = false;
    return 0;
  }
  /// The number of the next field and its wire type in type; 0 at the end or after an error.
  unsigned next(unsigned& type) {
    if (b.empty() || !ok) {
      return 0;
    }
    const auto k = varint();
    type = unsigned(k & 7);
    return unsigned(k >> 3);
  }
  /// A length-delimited field: its bytes.
  std::span<const std::byte> bytes() {
    const auto n = varint();
    if (n > b.size()) {
      ok = false;
      return {};
    }
    const auto r = b.first(n);
    b = b.subspan(n);
    return r;
  }
  /// A nested message.
  template <class M> void message(M& m) {
    In in{bytes()};
    dec(in, m);
    ok = ok && in.ok;
  }
  /// Skips a field of wire type 0 or 2.
  void skip(unsigned type) {
    if (type == 0) {
      varint();
    } else if (type == 2) {
      bytes();
    } else {
      ok = false;
    }
  }
};
/// Zigzag of a sint32.
inline std::uint64_t zig(std::int32_t v) {
  return std::uint32_t(v) << 1 ^ std::uint32_t(v >> 31);
}
/// The inverse of zig.
inline std::int32_t unzig(std::uint64_t v) {
  return std::int32_t(v >> 1) ^ -std::int32_t(v & 1);
}
/// Encodes Duration.
inline void enc(Out& o, const Duration& d) {
  o.field(1, std::uint64_t(d.seconds));
  o.field(2, std::uint64_t(std::int64_t(d.nanos)));
}
/// Encodes Reading.
inline void enc(Out& o, const Reading& m) {
  o.field(1, zig(m.centi_celsius));
  o.message(2, m.uptime);
}
/// Encodes PublishReadingRequest.
inline void enc(Out& o, const PublishReadingRequest& m) {
  o.message(1, m.reading);
}
/// Encodes ConfigureReportingRequest.
inline void enc(Out& o, const ConfigureReportingRequest& m) {
  o.message(1, m.interval);
}
/// Encodes ConfigureReportingResponse.
inline void enc(Out& o, const ConfigureReportingResponse& m) {
  o.message(1, m.interval);
}
/// Encodes ReplayReadingsRequest.
inline void enc(Out& o, const ReplayReadingsRequest& m) {
  o.field(1, std::uint64_t(std::int64_t(m.count)));
}
/// Encodes ReplayReadingsResponse.
inline void enc(Out& o, const ReplayReadingsResponse& m) {
  o.message(1, m.reading);
}
/// Encodes ReportUptimeRequest.
inline void enc(Out&, const ReportUptimeRequest&) {}
/// Encodes ReportUptimeResponse.
inline void enc(Out& o, const ReportUptimeResponse& m) {
  o.message(1, m.uptime);
}
/// Decodes Duration.
inline void dec(In& i, Duration& d) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 0) {
      d.seconds = std::int64_t(i.varint());
    } else if (f == 2 && t == 0) {
      d.nanos = std::int32_t(i.varint());
    } else {
      i.skip(t);
    }
  }
}
/// Decodes Reading.
inline void dec(In& i, Reading& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 0) {
      m.centi_celsius = unzig(i.varint());
    } else if (f == 2 && t == 2) {
      i.message(m.uptime);
    } else {
      i.skip(t);
    }
  }
}
/// Decodes PublishReadingRequest.
inline void dec(In& i, PublishReadingRequest& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 2) {
      i.message(m.reading);
    } else {
      i.skip(t);
    }
  }
}
/// Decodes ConfigureReportingRequest.
inline void dec(In& i, ConfigureReportingRequest& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 2) {
      i.message(m.interval);
    } else {
      i.skip(t);
    }
  }
}
/// Decodes ConfigureReportingResponse.
inline void dec(In& i, ConfigureReportingResponse& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 2) {
      i.message(m.interval);
    } else {
      i.skip(t);
    }
  }
}
/// Decodes ReplayReadingsRequest.
inline void dec(In& i, ReplayReadingsRequest& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 0) {
      m.count = std::int32_t(i.varint());
    } else {
      i.skip(t);
    }
  }
}
/// Decodes ReplayReadingsResponse.
inline void dec(In& i, ReplayReadingsResponse& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 2) {
      i.message(m.reading);
    } else {
      i.skip(t);
    }
  }
}
/// Decodes ReportUptimeRequest.
inline void dec(In& i, ReportUptimeRequest&) {
  for (unsigned t; i.next(t) != 0;) {
    i.skip(t);
  }
}
/// Decodes ReportUptimeResponse.
inline void dec(In& i, ReportUptimeResponse& m) {
  for (unsigned t, f; (f = i.next(t)) != 0;) {
    if (f == 1 && t == 2) {
      i.message(m.uptime);
    } else {
      i.skip(t);
    }
  }
}
}  // namespace wire

/// The codec of T from wire::enc and wire::dec: encode into the caller's buffer (BufferTooSmall when it is full), decode (InvalidArgument for bad bytes).
template <class T> struct WireCodec {
  /// Encodes v into out.
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    wire::Out o{out};
    wire::enc(o, v);
    return o.ok ? tpp::link::Result<std::size_t>(o.n) : tpp::link::Result<std::size_t>(tpp::link::Status::BufferTooSmall);
  }
  /// Decodes a T.
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    wire::In i{in};
    T v{};
    wire::dec(i, v);
    return i.ok ? tpp::link::Result<T>(v) : tpp::link::Result<T>(tpp::link::Status::InvalidArgument);
  }
};
/// The codec of PublishReadingRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::PublishReadingRequest> : WireCodec<acme::thermo::v1::PublishReadingRequest> {};
/// The codec of ConfigureReportingRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingRequest> : WireCodec<acme::thermo::v1::ConfigureReportingRequest> {};
/// The codec of ConfigureReportingResponse.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingResponse> : WireCodec<acme::thermo::v1::ConfigureReportingResponse> {};
/// The codec of ReplayReadingsRequest.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsRequest> : WireCodec<acme::thermo::v1::ReplayReadingsRequest> {};
/// The codec of ReplayReadingsResponse.
template <> struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsResponse> : WireCodec<acme::thermo::v1::ReplayReadingsResponse> {};
/// The codec of ReportUptimeRequest.
template <> struct tpp::link::CodecFor<acme::device::v1::ReportUptimeRequest> : WireCodec<acme::device::v1::ReportUptimeRequest> {};
/// The codec of ReportUptimeResponse.
template <> struct tpp::link::CodecFor<acme::device::v1::ReportUptimeResponse> : WireCodec<acme::device::v1::ReportUptimeResponse> {};
