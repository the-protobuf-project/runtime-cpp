// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/payload.hpp The messages of thermo.proto as nanopb's
 * generator wrote them (C structs with C names), under the names that the generated
 * service header uses, the generated service header itself, and the codecs of the
 * messages as CodecFor<T> of the C++ layer over the nanopb adapter (docs/nanopb.md of the
 * link repository). The aliases come first: thermo.service.hpp names the types as
 * acme::thermo::v1::Reading and includes nanopb's thermo.pb.h itself. No heap, no
 * exceptions. @ingroup link_examples */
#ifndef STARTER_CPP_PAYLOAD_HPP_
#define STARTER_CPP_PAYLOAD_HPP_

#include <cstdint>

#include "acme/thermo/v1/thermo.pb.h"
#include "tpp/link/nanopb.hpp"

namespace acme::thermo::v1 {
/// One temperature measurement.
using Reading = ::acme_thermo_v1_Reading;
/// The request to publish a reading.
using PublishReadingRequest = ::acme_thermo_v1_PublishReadingRequest;
/// The reply of PublishReading: no fields, never sent.
using PublishReadingResponse = ::acme_thermo_v1_PublishReadingResponse;
/// The request to change the reporting interval.
using ConfigureReportingRequest = ::acme_thermo_v1_ConfigureReportingRequest;
/// The interval the device uses after the change.
using ConfigureReportingResponse = ::acme_thermo_v1_ConfigureReportingResponse;
/// The request to replay stored readings.
using ReplayReadingsRequest = ::acme_thermo_v1_ReplayReadingsRequest;
/// One stored reading of a replay.
using ReplayReadingsResponse = ::acme_thermo_v1_ReplayReadingsResponse;
}  // namespace acme::thermo::v1

#include "acme/thermo/v1/thermo.service.hpp"  // generated; the bounds below are its constants

// The codecs, at global scope. The bound is the generated one; the macro checks at
// compile time that nanopb's struct holds it (TYPE_size >= MAX_SIZE).
/// The codec of PublishReadingRequest.
TPP_LINK_NANOPB_CODEC_FOR(acme::thermo::v1::PublishReadingRequest,
                          acme_thermo_v1_PublishReadingRequest,
                          acme::thermo::v1::link::kPublishReadingRequestMaxSize);
/// The codec of ConfigureReportingRequest.
TPP_LINK_NANOPB_CODEC_FOR(acme::thermo::v1::ConfigureReportingRequest,
                          acme_thermo_v1_ConfigureReportingRequest,
                          acme::thermo::v1::link::kConfigureReportingRequestMaxSize);
/// The codec of ConfigureReportingResponse.
TPP_LINK_NANOPB_CODEC_FOR(acme::thermo::v1::ConfigureReportingResponse,
                          acme_thermo_v1_ConfigureReportingResponse,
                          acme::thermo::v1::link::kConfigureReportingResponseMaxSize);
/// The codec of ReplayReadingsRequest.
TPP_LINK_NANOPB_CODEC_FOR(acme::thermo::v1::ReplayReadingsRequest,
                          acme_thermo_v1_ReplayReadingsRequest,
                          acme::thermo::v1::link::kReplayReadingsRequestMaxSize);
/// The codec of ReplayReadingsResponse.
TPP_LINK_NANOPB_CODEC_FOR(acme::thermo::v1::ReplayReadingsResponse,
                          acme_thermo_v1_ReplayReadingsResponse,
                          acme::thermo::v1::link::kReplayReadingsResponseMaxSize);

namespace starter {
/// The milliseconds of a Duration (0 for a negative one).
constexpr std::uint64_t DurationMs(const google_protobuf_Duration& d) {
  return d.seconds < 0 || d.nanos < 0
             ? 0u
             : static_cast<std::uint64_t>(d.seconds) * 1000u +
                   static_cast<std::uint64_t>(d.nanos) / 1000000u;
}
/// True when d is a Duration from min_ms to max_ms, the limits included, counted to the
/// nanosecond. False when it is below, above, negative in either field, a nanos field of
/// one second or more, or missing (all fields zero): nothing is rounded.
constexpr bool DurationWithin(const google_protobuf_Duration& d, std::uint64_t min_ms,
                              std::uint64_t max_ms) {
  if (d.seconds < 0 || d.nanos < 0 || d.nanos >= 1000000000 ||
      static_cast<std::uint64_t>(d.seconds) > max_ms / 1000u + 1u) {
    return false;
  }
  const std::uint64_t ns = static_cast<std::uint64_t>(d.seconds) * 1000000000u +
                           static_cast<std::uint64_t>(d.nanos);
  return ns >= min_ms * 1000000u && ns <= max_ms * 1000000u;
}
/// The Duration of some milliseconds.
constexpr google_protobuf_Duration DurationOf(std::uint64_t ms) {
  return {.seconds = static_cast<std::int64_t>(ms / 1000u),
          .nanos = static_cast<std::int32_t>(ms % 1000u * 1000000u)};
}
}  // namespace starter

#endif  // STARTER_CPP_PAYLOAD_HPP_
