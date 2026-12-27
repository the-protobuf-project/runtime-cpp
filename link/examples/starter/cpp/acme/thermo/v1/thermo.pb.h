// The messages of thermo.proto (package acme.thermo.v1) as C++ structs, by hand: the types that the generated service header names. The codec of each is in
// ../../../codec.hpp (CodecFor<T>); this file is where a generated message type or a hand-written one such as these goes. No heap, no exceptions.
#ifndef STARTER_CPP_ACME_THERMO_V1_THERMO_PB_H_
#define STARTER_CPP_ACME_THERMO_V1_THERMO_PB_H_

#include <cstdint>

namespace google::protobuf {
/// google.protobuf.Duration: seconds and nanoseconds.
struct Duration {
  std::int64_t seconds = 0;  ///< Whole seconds.
  std::int32_t nanos = 0;    ///< Nanoseconds, 0 to 999999999 for a duration of this device.
};
}  // namespace google::protobuf

namespace acme::thermo::v1 {
/// One temperature measurement.
struct Reading {
  std::int32_t centi_celsius = 0;       ///< Temperature in hundredths of a degree Celsius (2150 is 21.50 degrees).
  google::protobuf::Duration uptime{};  ///< Time since the device started, when the reading was taken.
};
/// The request to publish a reading.
struct PublishReadingRequest {
  Reading reading{};  ///< The reading to publish.
};
/// The reply of PublishReading: no fields, and never sent (a topic has no reply on the wire).
struct PublishReadingResponse {};
/// The request to change the reporting interval.
struct ConfigureReportingRequest {
  google::protobuf::Duration interval{};  ///< The new interval between two readings, from 100 ms to 60 s.
};
/// The interval the device uses after the change.
struct ConfigureReportingResponse {
  google::protobuf::Duration interval{};  ///< The interval now in use, which may be longer than asked.
};
/// The request to replay stored readings.
struct ReplayReadingsRequest {
  std::int32_t count = 0;  ///< How many of the most recent readings to send, from 1 to 60.
};
/// One stored reading of a replay.
struct ReplayReadingsResponse {
  Reading reading{};  ///< The stored reading.
};
}  // namespace acme::thermo::v1

namespace starter {
/// The milliseconds of a Duration (0 for a negative one).
constexpr std::uint64_t DurationMs(const google::protobuf::Duration& d) {
  return d.seconds < 0 || d.nanos < 0 ? 0u : static_cast<std::uint64_t>(d.seconds) * 1000u + static_cast<std::uint64_t>(d.nanos) / 1000000u;
}
/// The Duration of some milliseconds.
constexpr google::protobuf::Duration DurationOf(std::uint64_t ms) {
  return {.seconds = static_cast<std::int64_t>(ms / 1000u), .nanos = static_cast<std::int32_t>(ms % 1000u * 1000000u)};
}
}  // namespace starter

#endif  // STARTER_CPP_ACME_THERMO_V1_THERMO_PB_H_
