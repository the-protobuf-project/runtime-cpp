// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/service/host_program.hpp The host program of generator.md 12.11 (C++), as a class that a test steps: the same two services, the same subscription, the same three calls, over a wire in memory and a clock
 * that the test moves. What a test must see is added: the statuses of the set-up and of the three calls, and what the callbacks were given. @ingroup link_tests */
#ifndef TPP_TESTS_SERVICE_HOST_PROGRAM_HPP_
#define TPP_TESTS_SERVICE_HOST_PROGRAM_HPP_

#include <array>
#include <vector>

#include "device_program.hpp"

namespace tpp_test::svc {

/// The host of 12.11: subscribes to the readings, then configures the reporting, replays five readings and asks for the uptime, once the session is open.
class HostProgram {
 public:
  /// Connects over end (which it takes over), takes both services and subscribes; false when any of it failed.
  bool Start(memory::End end) {
    auto made = memory::Connect(storage_, end, MakeConfig());
    if (!made) {
      return false;
    }
    conn_ = made.value();
    thermometer_.emplace(tl::Thermometer::Use(conn_, tl::Thermometer::Codecs{}));
    device_.emplace(dl::Device::Use(conn_, dl::Device::Codecs{}));
    if (!thermometer_->status() || !device_->status()) {
      return false;
    }
    conn_->on_event([this](const Event& e) {
      if (e.code == Ev::Open) {
        opened = e.arg;
      }
    });
    subscribed = thermometer_->PublishReading().Subscribe([this](const PublishReadingRequest& m) { readings.push_back(m.reading.centi_celsius); });
    return subscribed.ok();
  }
  /// One turn of the loop of 12.11 at time now: the three calls when the session is open, then the link. Returns when to come back.
  /// A call that answers WouldBlock (a slot or the channel is taken by another request) is asked again at the next turn: that is a normal result, not a rejection (12.8).
  std::uint64_t Step(std::uint64_t now) {
    if (conn_->state() == State::Open) {
      Ask(now);
    }
    return conn_.pump(now);
  }
  /// True when the three calls have ended.
  bool Done() const {
    return configure_done && replay_done && uptime_done;
  }
  /// Closes the link (the Connect owns the wire end).
  void Close() {
    conn_.close();
  }
  /// A hook for a test: gives n kept items of the replay back to the link (consume), which grants the device that much credit again.
  Status Consume(std::uint32_t n, std::uint64_t now) {
    return conn_->consume(Side::Caller, replay_.id(), n, now);
  }
  /// The connection.
  const Connection& conn() const {
    return conn_;
  }
  /// The first service.
  tl::Thermometer& thermometer() {
    return thermometer_.value();
  }
  /// The second service.
  dl::Device& device() {
    return device_.value();
  }
  /// The replay call, to cancel it.
  tpp::link::Call& replay_call() {
    return replay_;
  }
  bool keep_items = false;        ///< A test says: do not consume the replayed items (a slow consumer); held counts them.
  std::uint32_t held = 0;         ///< Items kept and not yet consumed by Consume.
  Status subscribed;              ///< The result of Subscribe.
  std::array<Status, 3> calls{};  ///< What the three calls answered the last time they were issued.
  int opened = 0;                 ///< The agreed id count of Ev::Open, 0 before it.
  bool configure_done = false, replay_done = false, uptime_done = false;  ///< The three calls have ended.
  bool configured = false;                                                ///< ConfigureReporting ended Ok.
  Rpc replay_status = Rpc::Unknown;                                       ///< The status that ended the replay.
  std::uint64_t uptime_ms = 0;                                            ///< The uptime the device reported.
  std::vector<std::int32_t> readings;                                     ///< The readings published by the device, as they arrived.
  std::vector<std::int32_t> old_readings;                                 ///< The replayed readings.

 private:
  /// Issues each call that is not issued yet; a rejection other than WouldBlock ends it with its status in calls.
  void Ask(std::uint64_t now) {
    if (!started_[0]) {
      auto a = thermometer_.value().ConfigureReporting().Call(
          ConfigureReportingRequest{.interval = from_ms(1000)},
          [this](const Outcome<ConfigureReportingResponse>& o) {
            configured = o.ok();
            configure_done = true;
          },
          now);
      calls[0] = a.status();
      if (a) {
        configure_ = std::move(a.value());
      }
      started_[0] = a.ok() || a.status() != Status::WouldBlock, configure_done = configure_done || (!a && a.status() != Status::WouldBlock);
    }
    if (!started_[1]) {
      auto b = thermometer_.value().ReplayReadings().Call(
          ReplayReadingsRequest{.count = 5},
          [this](Incoming<ReplayReadingsResponse>& in) -> Status {  // Ok: taken, and the layer consumes it
            old_readings.push_back(in.value->reading.centi_celsius);
            if (keep_items) {
              in.keep(), ++held;  // a slow consumer: the credit stays with the item until Consume
            }
            return Status::Ok;
          },
          [this](Rpc status) { replay_status = status, replay_done = true; }, now);
      calls[1] = b.status();
      if (b) {
        replay_ = std::move(b.value());
      }
      started_[1] = b.ok() || b.status() != Status::WouldBlock,
      replay_done = replay_done || (!b && b.status() != Status::WouldBlock);  // Unsupported: no streaming in this build
    }
    if (!started_[2]) {
      auto c = device_.value().ReportUptime().Call(
          ReportUptimeRequest{},  // a call of the second service
          [this](const Outcome<ReportUptimeResponse>& o) { uptime_ms = o.ok() ? millis(o.value.uptime) : 0, uptime_done = true; }, now);
      calls[2] = c.status();
      if (c) {
        uptime_ = std::move(c.value());
      }
      started_[2] = c.ok() || c.status() != Status::WouldBlock, uptime_done = uptime_done || (!c && c.status() != Status::WouldBlock);
    }
  }
  Store storage_;                                ///< All the memory: the link, its handlers, its calls.
  Connection conn_;                              ///< The link of storage_.
  std::optional<tl::Thermometer> thermometer_;   ///< The first service.
  std::optional<dl::Device> device_;             ///< The second service.
  bool started_[3]{};                            ///< The call was issued, or rejected for good.
  tpp::link::Call configure_, replay_, uptime_;  ///< A Call cancels its call when it is destroyed, without its callable: keep all three until done.
};

}  // namespace tpp_test::svc

#endif  // TPP_TESTS_SERVICE_HOST_PROGRAM_HPP_
