// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

#pragma once
/** @file link/tests/service/messages.hpp messages.hpp: the messages of the example, by
 * hand, as 12.11 of generator.md lists them (doc comments added); their codecs are in
 * payload.hpp. @ingroup link_tests */
#include <cstdint>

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
  /// The temperature, in hundredths of a degree Celsius.
  std::int32_t centi_celsius = 0;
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
