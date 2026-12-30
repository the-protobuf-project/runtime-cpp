// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/thermometer/device.hpp
 * The application of the thermometer device, the same source on a computer and on a
 * board: it serves SetInterval, publishes a reading with an acknowledgement every
 * interval, and runs the loop of api.md section 7.1 (pump, then wait until the time that
 * pump gave back) over a Connection. It knows no transport, no operating system and no
 * board: the Connection comes from a factory in the program's main, and the only call
 * into the platform layer is the clock, tpp_os_now_ms.
 * @ingroup link_examples */
#ifndef TPP_LINK_EXAMPLES_THERMOMETER_DEVICE_HPP_
#define TPP_LINK_EXAMPLES_THERMOMETER_DEVICE_HPP_

#include <cstdint>
#include <cstdio>

#include "link/drivers/conn/conn.hpp"
#include "link/examples/thermometer/contract.hpp"
#include "link/platforms/os/os.h"

namespace thermometer {

/** The device: one per Connection, which it serves and publishes on. Not copyable (the
 * handlers keep its address); keep it where it is. */
class Device {
 public:
  /** A device over c; call Start before the first Step. */
  explicit Device(const tpp::link::Connection& c) : c_(c) {}
  /** Not copyable: the handler of SetInterval points at this object. */
  Device(const Device&) = delete;
  /** Not assignable. */
  Device& operator=(const Device&) = delete;

  /**
   * Serves SetInterval: the answer is the interval now in use, which is the one asked and
   * takes effect at the next reading. An interval below kMinIntervalMs (none: 0 too) or
   * above kMaxIntervalMs ends the call with InvalidArgument, no response, and changes
   * nothing. Ok, or what the link answers.
   */
  //! [serve]
  tpp::link::Status Start() {
    return c_->serve(
        kSetInterval,
        [this](const Interval& want,
               tpp::link::Reply<Interval> reply) -> tpp::link::Status {
          if (want.ms < kMinIntervalMs || want.ms > kMaxIntervalMs) {
            return reply.fail(tpp::link::Rpc::InvalidArgument);  // outside the contract
          }
          if (!reply.ok(want)) {
            return tpp::link::Status::Busy;  // nothing done: the caller may send it again
          }
          interval_ms_ = want.ms;
          ++served_;
          std::printf("device: interval is now %u ms\n", static_cast<unsigned>(want.ms));
          return tpp::link::Status::Ok;
        });
  }
  //! [serve]

  /**
   * One round: publishes a reading when the session is open, none is waiting for its
   * acknowledgement and the time has come; then pumps. Returns when to come back, in
   * milliseconds of tpp_os_now_ms: the time that pump gave back or the time of the next
   * reading, whichever is earlier.
   */
  std::uint64_t Step(std::uint64_t now) {
    if (!c_.open()) {
      return UINT64_MAX;
    }
    if (!in_flight_ && now >= due_ms_ && c_->state() == tpp::link::State::Open) {
      Publish(now);
    }
    const std::uint64_t next = c_.pump(now);
    const bool waiting =
        !in_flight_ &&
        c_->state() ==
            tpp::link::State::Open;  // a reading is due at due_ms_, not by an event
    return waiting && due_ms_ < next ? due_ms_ : next;
  }

  /**
   * True when a loop that was asked for that many readings acknowledged and that many
   * calls served has what it asked for: both counts are reached, and at least one was
   * asked (0 and 0 ask for nothing, so such a loop ends only with the Connection). The
   * two counts arrive in any order: an acknowledgement may reach the device before the
   * call that the app made first, so a loop that waits for readings only can end with the
   * call unanswered.
   */
  bool Finished(std::uint32_t readings, std::uint32_t calls) const {
    return (readings != 0 || calls != 0) && acknowledged_ >= readings && served_ >= calls;
  }

  /**
   * The loop of the device: Step, then wait until the time that Step gave back, for as
   * long as the Connection lives (or until Finished(readings, calls), when one of them is
   * not 0: that many readings acknowledged and that many calls of SetInterval served). A
   * wait that returns early is harmless: the next Step looks again.
   */
  void Run(std::uint32_t readings = 0, std::uint32_t calls = 0) {
    while (c_.open() && !Finished(readings, calls)) {
      c_.wait(Step(tpp_os_now_ms()));
    }
  }

  /** The readings that the app has acknowledged. */
  std::uint32_t acknowledged() const {
    return acknowledged_;
  }
  /** The calls of SetInterval that the device has answered with Ok. */
  std::uint32_t served() const {
    return served_;
  }
  /** The time between two readings now, in milliseconds (1000 until the app calls
   * SetInterval). */
  std::uint32_t interval_ms() const {
    return interval_ms_;
  }

 private:
  /** Publishes the next reading and schedules the one after it; a refusal (the queue is
   * full) is tried again in 100 ms. */
  void Publish(std::uint64_t now) {
    const Reading r{
        2150 + static_cast<std::int32_t>(
                   sent_ % 100)};  // a stand-in for a sensor: 21.50 C, then a little more
    const bool done =
        static_cast<bool>(c_->publish(kReading, r, now, [this](tpp::link::Rpc rpc) {
          in_flight_ = false;
          if (rpc == tpp::link::Rpc::Ok) {
            ++acknowledged_;
          }
        }));
    in_flight_ = done;
    if (done) {
      ++sent_;
    }
    due_ms_ = now + (done ? interval_ms_ : 100U);
  }

  tpp::link::Connection c_;           ///< The link of the device.
  std::uint64_t due_ms_ = 0;          ///< When the next reading is due.
  std::uint32_t interval_ms_ = 1000;  ///< The time between readings.
  std::uint32_t sent_ = 0;            ///< The readings published.
  std::uint32_t acknowledged_ = 0;    ///< The readings acknowledged.
  std::uint32_t served_ = 0;          ///< The calls of SetInterval answered with Ok.
  /// A reading waits for its acknowledgement: the link allows one.
  bool in_flight_ = false;
};

}  // namespace thermometer

#endif  // TPP_LINK_EXAMPLES_THERMOMETER_DEVICE_HPP_
