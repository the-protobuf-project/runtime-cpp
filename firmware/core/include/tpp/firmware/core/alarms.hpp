// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/alarms.hpp alarms.hpp: the alarm table
 * of the runner: a fixed set of alarms, each a time the application asked to be called
 * at, once or every period. @ingroup fw_core */
#ifndef TPP_FIRMWARE_ALARMS_HPP_
#define TPP_FIRMWARE_ALARMS_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/firmware/common/hook.hpp"
#include "tpp/link.hpp"  // Status and Result of Link

namespace tpp::fw {

/// A handle on an alarm: its slot and a count that makes an old handle useless. 0 is no
/// alarm.
using AlarmId = std::uint32_t;

/// The alarms. No heap; a plain array. The runner owns one; time is always a parameter.
class AlarmTable {
 public:
  static constexpr std::size_t kMax = 8;  ///< Alarms that can be set at once.

  /// Sets an alarm at when (milliseconds of the runner), repeating every period ms (0:
  /// once). WouldBlock when all are set. @param when the time, in the runner's ms
  /// @param period the period, in ms, 0 for once @param fn what to call @return the id of
  /// the alarm, or WouldBlock
  link::Result<AlarmId> set(std::uint64_t when, std::uint64_t period,
                            Hook<std::uint64_t> fn);
  /// Cancels an alarm; NotFound when it is gone already (an alarm that ran once is gone),
  /// or for an id that never was. @param id the alarm @return Status::Ok, or the error as
  /// above
  link::Status cancel(AlarmId id);
  /// Calls every alarm that is due at now, in slot order; a repeating alarm that was
  /// missed runs once, not again to catch up, and its next time is after now. @param now
  /// the time now, in ms
  void run(std::uint64_t now);
  /// The due time that comes first (UINT64_MAX: none). @return the due time that comes
  /// first
  std::uint64_t next() const;
  /// How many alarms are set. @return how many alarms are set
  std::size_t count() const;

 private:
  /// One alarm.
  struct Alarm {
    bool used = false;  ///< Set.
    std::uint64_t when = 0 /**< Next time. */,
                  period = 0;  ///< The period, and 0 for once.
    /// The handle of this use of the slot.
    AlarmId id = 0;
    Hook<std::uint64_t> fn;  ///< What to call.
  };
  Alarm alarms_[kMax];      ///< The alarms.
  std::uint32_t uses_ = 0;  ///< Alarms set so far: the count inside the handles.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_ALARMS_HPP_
