// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

#pragma once
/** @file link/tests/service/payload.hpp payload.hpp: the protobuf codecs of the messages
 * of the example (messages.hpp), by hand, as 12.11 of generator.md lists them (doc
 * comments added), over the wire format of wire.hpp. The interface is CodecFor<T>
 * of 13.1; no nanopb. @ingroup link_tests */
#include <cstddef>
#include <cstdint>
#include <span>
#include <tpp/link.hpp>

#include "messages.hpp"
#include "wire.hpp"

namespace wire {
using namespace acme::thermo::v1;
using namespace acme::device::v1;
using google::protobuf::Duration;  ///< The Duration of the example.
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

/// The codec of T from wire::enc and wire::dec: encode into the caller's buffer
/// (BufferTooSmall when it is full), decode (InvalidArgument for bad bytes).
template <class T> struct WireCodec {
  /// Encodes v into out.
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    wire::Out o{out};
    wire::enc(o, v);
    return o.ok ? tpp::link::Result<std::size_t>(o.n)
                : tpp::link::Result<std::size_t>(tpp::link::Status::BufferTooSmall);
  }
  /// Decodes a T.
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    wire::In i{in};
    T v{};
    wire::dec(i, v);
    return i.ok ? tpp::link::Result<T>(v)
                : tpp::link::Result<T>(tpp::link::Status::InvalidArgument);
  }
};
/// The codec of PublishReadingRequest.
template <>
struct tpp::link::CodecFor<acme::thermo::v1::PublishReadingRequest>
    : WireCodec<acme::thermo::v1::PublishReadingRequest> {};
/// The codec of ConfigureReportingRequest.
template <>
struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingRequest>
    : WireCodec<acme::thermo::v1::ConfigureReportingRequest> {};
/// The codec of ConfigureReportingResponse.
template <>
struct tpp::link::CodecFor<acme::thermo::v1::ConfigureReportingResponse>
    : WireCodec<acme::thermo::v1::ConfigureReportingResponse> {};
/// The codec of ReplayReadingsRequest.
template <>
struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsRequest>
    : WireCodec<acme::thermo::v1::ReplayReadingsRequest> {};
/// The codec of ReplayReadingsResponse.
template <>
struct tpp::link::CodecFor<acme::thermo::v1::ReplayReadingsResponse>
    : WireCodec<acme::thermo::v1::ReplayReadingsResponse> {};
/// The codec of ReportUptimeRequest.
template <>
struct tpp::link::CodecFor<acme::device::v1::ReportUptimeRequest>
    : WireCodec<acme::device::v1::ReportUptimeRequest> {};
/// The codec of ReportUptimeResponse.
template <>
struct tpp::link::CodecFor<acme::device::v1::ReportUptimeResponse>
    : WireCodec<acme::device::v1::ReportUptimeResponse> {};
