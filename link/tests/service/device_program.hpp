// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/service/device_program.hpp The device program of generator.md 12.11
 * (C++), as a class that a test steps: the same limits, the same two services on one
 * link, the same handlers and the same loop, over a wire in memory and a clock that the
 * test moves. Only what a test must see is added: the statuses of the set-up and a record
 * of what the handlers were told. @ingroup link_tests */
#ifndef TPP_TESTS_SERVICE_DEVICE_PROGRAM_HPP_
#define TPP_TESTS_SERVICE_DEVICE_PROGRAM_HPP_

#include <algorithm>
#include <optional>
#include <vector>

#include "acme.table.hpp"
#include "acme/device/v1/Device.service.hpp"
#include "acme/thermo/v1/Thermometer.service.hpp"
#include "link/drivers/memory/memory.hpp"
#include "payload.hpp"

namespace tpp_test::svc {

namespace tl = acme::thermo::v1::link;  ///< The Thermometer service.
namespace dl = acme::device::v1::link;  ///< The Device service.
using namespace tpp::link;
using acme::device::v1::ReportUptimeRequest;         ///< ReportUptimeRequest.
using acme::device::v1::ReportUptimeResponse;        ///< ReportUptimeResponse.
using acme::thermo::v1::ConfigureReportingRequest;   ///< ConfigureReportingRequest.
using acme::thermo::v1::ConfigureReportingResponse;  ///< ConfigureReportingResponse.
using acme::thermo::v1::PublishReadingRequest;       ///< PublishReadingRequest.
using acme::thermo::v1::Reading;                     ///< Reading.
using acme::thermo::v1::ReplayReadingsRequest;       ///< ReplayReadingsRequest.
using acme::thermo::v1::ReplayReadingsResponse;      ///< ReplayReadingsResponse.

/// The limits of both programs of 12.11: the table's channels and handlers, a window
/// of 2.
inline constexpr Limits kLimits{.max_packet = 244,
                                .mtu = 244,
                                .channels = acme_table::kChannelsNeeded,
                                .max_message = 256,
                                .rx_slots = 1,
                                .tx_slots = 2,
                                .max_calls = 3,
                                .handlers = acme_table::kHandlersNeeded,
                                .stream_window = 2};
static_assert(
    acme_table::Fits(kLimits));  // channels, max_message, handlers (all services and the
                                 // retired ids) and the window are enough

/// The Config of both programs: the table unit's numbers and the protobuf codec.
inline Config MakeConfig() {
  return Config{.names = acme_table::kNames,
                .schema_digest = acme_table::kSchemaDigest,
                .codecs = {Codec::Protobuf}};
}

/// The memory of one program: the link, its handlers, its calls.
using Store = Storage<kLimits>;

/// The device of 12.11: serves ConfigureReporting, ReplayReadings and ReportUptime,
/// publishes a reading every interval, and replays the stored readings on request.
class DeviceProgram {
 public:
  /// Connects over end (which it takes over), takes both services and installs the
  /// handlers; false when any of it failed (see the statuses).
  bool Start(memory::End end) {
    auto made = memory::Connect(storage_, end, MakeConfig());
    if (!made) {
      return false;
    }
    conn_ = made.value();
    thermometer_.emplace(tl::Thermometer::Use(
        conn_, tl::Thermometer::Codecs{}));  // borrows the link; Use refuses a link of
                                             // another table
    device_.emplace(dl::Device::Use(
        conn_, dl::Device::Codecs{}));  // a second service on the same link
    if (!thermometer_->status() || !device_->status()) {
      return false;
    }
    conn_->on_event([this](const Event& e) {
      if (e.code == Ev::Lost) {
        ++lost;
      }
    });
    configure = thermometer_->ConfigureReporting().Serve(
        [this](const ConfigureReportingRequest& req,
               Reply<ConfigureReportingResponse> reply) -> Status {
          if (!reply.ok(ConfigureReportingResponse{.interval = req.interval})) {
            return Status::Busy;  // nothing done yet: the host sends it again
          }
          interval_ms_ = millis(req.interval);
          return Status::Ok;
        });
    uptime = device_->ReportUptime().Serve(
        [this](const ReportUptimeRequest&, Reply<ReportUptimeResponse> reply) -> Status {
          return reply.ok(ReportUptimeResponse{.uptime = from_ms(now_)}) ? Status::Ok
                                                                         : Status::Busy;
        });
    replays = thermometer_->ReplayReadings().Serve(
        [this](Incoming<ReplayReadingsRequest>& in,
               StreamReply<ReplayReadingsResponse> out) -> Status {
          if (in.step == Step::Start) {
            if (replay_.active) {
              return Status::Busy;  // one replay at a time: the host sends the REQUEST
                                    // again
            }
            const auto n = std::min<std::uint32_t>(
                static_cast<std::uint32_t>(in.value->count), stored_);
            replay_ = Replay{out, stored_ - n, stored_, true};
            replay_size = n;
          } else if (in.step == Step::Failed || in.step == Step::Ended) {
            replay_.active = false;  // Failed: a reply item failed for the host. Ended:
                                     // cancelled, expired or session lost
            if (in.step == Step::Ended) {
              ended.push_back(in.status);
            }
          }
          return Status::Ok;
        });
    return configure.ok() && uptime.ok() && (replays.ok() || !tpp_test_streaming);
  }
  /// One turn of the loop of 12.11 at time now: a reading when it is due, the replay as
  /// far as the credit goes, then the link. Returns when to come back.
  std::uint64_t Step(std::uint64_t now) {
    now_ = now;
    if (now >= next_reading_) {
      const Reading r{.centi_celsius = 2150, .uptime = from_ms(now)};
      if (stored_ < 16) {
        store_[stored_++] = r;
      }
      const Status sent = thermometer_.value().PublishReading().Send(
          PublishReadingRequest{.reading = r}, now);
      if (sent) {
        ++published;
      }
      next_reading_ =
          now + (sent ? interval_ms_ : 50);  // an error (NOT_OPEN): retry soon
    }
    if (replay_.active) {  // credit: a send says WouldBlock when the host has no room
      Status st = Status::Ok;
      if (replay_.at < replay_.end) {
        st = replay_.out.send(ReplayReadingsResponse{.reading = store_[replay_.at]});
        if (st) {
          ++replay_.at;
        }
      }
      if (st && replay_.at == replay_.end) {
        st = replay_.out.finish();  // the REPLY: status Ok, no payload
      }
      if (st == Status::NotFound || (st && replay_.at == replay_.end)) {
        replay_.active = false;  // NotFound: the call ended without us; else: finished
      }
    }
    return std::min(conn_.pump(now), next_reading_);
  }
  /// Closes the link (the Connect owns the wire end).
  void Close() {
    conn_.close();
  }
  /// A hook for a test: stores n readings at once (up to the 16 of the store), as if the
  /// device had run for a while.
  void Preload(std::uint32_t n) {
    for (; n > 0 && stored_ < 16; --n) {
      store_[stored_++] =
          Reading{.centi_celsius = 2000 + static_cast<std::int32_t>(stored_),
                  .uptime = from_ms(stored_)};
    }
  }
  /// The connection, for a test that looks at the link.
  const Connection& conn() const {
    return conn_;
  }
  /// The services, for a test that uses their other operations.
  tl::Thermometer& thermometer() {
    return thermometer_.value();
  }
  /// The second service.
  dl::Device& device() {
    return device_.value();
  }
  /// True while a replay is in progress.
  bool replaying() const {
    return replay_.active;
  }
  /// How many readings were stored, and the interval the host set.
  std::uint32_t stored() const {
    return stored_;
  }
  /// The reporting interval in milliseconds.
  std::uint64_t interval_ms() const {
    return interval_ms_;
  }
  Status configure, uptime, replays;  ///< The results of the three Serve calls.
  int published = 0;                  ///< Readings accepted by the link.
  /// How many readings the latest replay was to send.
  std::uint32_t replay_size = 0;
  int lost = 0;            ///< Ev::Lost events seen.
  std::vector<Rpc> ended;  ///< The status of each Step::Ended of the replay.

 private:
  /// A replay in progress: the right to answer, the next stored reading, the end, and
  /// whether it is active.
  struct Replay {
    StreamReply<ReplayReadingsResponse> out{nullptr, 0};  ///< The right to answer.
    /// The next reading and the end.
    std::uint32_t at = 0, end = 0;
    /// True from the Start to the end of the call.
    bool active = false;
  };
  /// False in a build without streaming calls.
  static constexpr bool tpp_test_streaming = TPP_LINK_STREAMING != 0;
  /// All the memory: the link, its handlers, its calls.
  Store storage_;
  /// The link of storage_.
  Connection conn_;
  /// The first service.
  std::optional<tl::Thermometer> thermometer_;
  /// The second service.
  std::optional<dl::Device> device_;
  /// The interval, the time of the next reading, the clock.
  std::uint64_t interval_ms_ = 2000, next_reading_ = 0, now_ = 0;
  /// The stored readings: no heap.
  Reading store_[16];
  std::uint32_t stored_ = 0;  ///< How many.
  /// The replay in progress.
  Replay replay_;
};

}  // namespace tpp_test::svc

#endif  // TPP_TESTS_SERVICE_DEVICE_PROGRAM_HPP_
