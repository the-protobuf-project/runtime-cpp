// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/replay_rig.hpp A rig for the tests of the replay of
 * the two starter devices: the device (the C one or the C++ one, behind the same few
 * calls) on one end of a wire in memory, a host on the other end, and a clock that the
 * test moves one millisecond at a time. The host is the C++ layer with the descriptors of
 * the generated service: it calls ConfigureReporting and ReplayReadings, and it can lose
 * the units it sent in its last turn (an acknowledgement that does not arrive), so that a
 * test puts the device in a given state without a sleep. @ingroup link_examples */
#ifndef STARTER_CPP_REPLAY_RIG_HPP_
#define STARTER_CPP_REPLAY_RIG_HPP_

#include <cstdint>
#include <optional>

#include "c_rig.h"
#include "device.hpp"
#include "link/drivers/memory/memory.hpp"
#include "under_test.hpp"

namespace starter_test {

/// The wire, the device under test and the host, with the clock; a turn is the device,
/// then the host, then a millisecond.
class Scene {
 public:
  /// A scene for device d (which outlives it).
  explicit Scene(DeviceUnderTest& d) : device_(d) {}
  /// Closes the host and the device before the wire goes: a link says goodbye over it.
  ~Scene() {
    host_.close(), device_.Close();
  }
  /// Not copyable.
  Scene(const Scene&) = delete;
  /// Not assignable.
  Scene& operator=(const Scene&) = delete;

  /// Starts both ends and moves the clock in steps of 10 ms until the session is open and
  /// the device has taken 6 readings (so that a replay of up to 6 has something to send).
  bool Open() {
    const auto made = tpp::link::memory::Connect(storage_, wire_.b(), starter::kConfig);
    if (!wire_.status().ok() || !made || !device_.Open(wire_.a(), now_)) {
      return false;
    }
    host_ = made.value();
    for (int i = 0; i < 4000 && !(host_->state() == tpp::link::State::Open &&
                                  device_.Readings() >= 6);
         ++i, now_ += 10) {
      device_.Turn(now_);
      (void)host_.pump(now_);
    }
    return host_->state() == tpp::link::State::Open && device_.Readings() >= 6;
  }
  /// One turn: the device at the current time, the host, then the clock moves 1 ms. n
  /// turns when n is given.
  void Turn(int n = 1) {
    for (int i = 0; i < n; ++i, ++turns_, ++now_) {
      device_.Turn(now_);
      (void)host_.pump(now_);
    }
  }
  /// Turns until done() holds or max turns have passed; true when done() holds.
  template <class F> bool Until(const F& done, int max) {
    for (int i = 0; i < max && !done(); ++i) {
      Turn();
    }
    return done();
  }
  /// A turn of the host alone: what it sends waits on the wire for the device.
  void HostTurn() {
    (void)host_.pump(now_);
    ++now_, ++turns_;
  }
  /// Loses the units that the host has sent and the device has not taken yet (the
  /// acknowledgement of its last turn, say): the device's reply stays unacknowledged
  /// until it sends it again.
  void LoseHostUnits() {
    std::uint8_t buf[starter::kUnit];
    for (std::uint32_t n = 1; n != 0;) {
      n = 0;
      (void)tpp_host_queue_pop_unit(wire_.b().pair->end[1].tx, buf, sizeof buf, &n);
    }
  }
  /// Calls ConfigureReporting(ms); Ok when the call was queued. configured() and
  /// refused() count how the calls ended.
  tpp::link::Status Configure(std::uint64_t ms) {
    return Configure(starter::ConfigureReportingRequest{
        .has_interval = true, .interval = starter::DurationOf(ms)});
  }
  /// The same with the request as it is (no interval, a negative one): last_status() and
  /// last_response() say how the call ended.
  tpp::link::Status Configure(const starter::ConfigureReportingRequest& req) {
    auto r = host_->call(
        starter::tl::kConfigureReporting, req, 2000,
        [this](const tpp::link::Outcome<starter::ConfigureReportingResponse>& o) {
          ++(o.ok() ? configured_ : refused_), last_status_ = o.status,
                                               last_response_ = o.value;
        },
        now_);
    if (r) {
      (void)r.value().detach();
    }
    return r.status();
  }
  /// Calls ReplayReadings(count); Ok when the call was queued. items(), replay_done() and
  /// replay_status() say how it goes.
  tpp::link::Status Replay(std::int32_t count) {
    auto r = host_->call(
        starter::tl::kReplayReadings, starter::ReplayReadingsRequest{.count = count},
        10000,
        [this](tpp::link::Incoming<starter::ReplayReadingsResponse>&) {
          return ++items_, tpp::link::Status(tpp::link::Status::Ok);
        },
        [this](tpp::link::Rpc s) {
          replay_done_ = true, replay_status_ = s, done_turn_ = turns_;
        },
        now_);
    if (r) {
      (void)r.value().detach();
    }
    return r.status();
  }
  /// The ConfigureReporting calls that ended Ok.
  int configured() const {
    return configured_;
  }
  /// The ConfigureReporting calls that ended with another status.
  int refused() const {
    return refused_;
  }
  /// The status that ended the last ConfigureReporting call (Unavailable until one
  /// ended), and its response (all zero when it had none).
  tpp::link::Rpc last_status() const {
    return last_status_;
  }
  /// See last_status.
  const starter::ConfigureReportingResponse& last_response() const {
    return last_response_;
  }
  /// The reply items that the host took.
  int items() const {
    return items_;
  }
  /// True once the replay call ended.
  bool replay_done() const {
    return replay_done_;
  }
  /// The status that ended the replay call.
  tpp::link::Rpc replay_status() const {
    return replay_status_;
  }
  /// The turn (counted from the start of the scene) at which the replay call ended.
  int done_turn() const {
    return done_turn_;
  }
  /// The turns so far.
  int turns() const {
    return turns_;
  }
  /// The device.
  DeviceUnderTest& device() {
    return device_;
  }

 private:
  /// The wire: the device on end 0, the host on end 1.
  tpp::link::memory::Wire<starter::kUnit> wire_;
  /// The memory of the link of the host (the limits of the device: the same table).
  tpp::link::Storage<starter::kLimits> storage_;
  tpp::link::Connection host_;  ///< The link of the host.
  DeviceUnderTest& device_;     ///< The device.
  std::uint64_t now_ = 1000;    ///< The clock, in milliseconds.
  /// Turns taken; calls that ended Ok and otherwise; items taken; when the replay ended.
  int turns_ = 0, configured_ = 0, refused_ = 0, items_ = 0, done_turn_ = -1;
  /// The replay call ended.
  bool replay_done_ = false;
  /// How the last ConfigureReporting ended.
  tpp::link::Rpc last_status_ = tpp::link::Rpc::Unavailable;
  starter::ConfigureReportingResponse last_response_{};         ///< Its response.
  tpp::link::Rpc replay_status_ = tpp::link::Rpc::Unavailable;  ///< How it ended.
};

}  // namespace starter_test

#endif  // STARTER_CPP_REPLAY_RIG_HPP_
