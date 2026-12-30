// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/alarms.cpp alarms.cpp: the alarm table. No heap; a handler may
 * set or cancel alarms, also its own. @ingroup fw_core */
#include "tpp/firmware/core/alarms.hpp"

namespace tpp::fw {

link::Result<AlarmId> AlarmTable::set(std::uint64_t when, std::uint64_t period,
                                      Hook<std::uint64_t> fn) {
  for (std::size_t i = 0; i < kMax; ++i) {
    if (alarms_[i].used) {
      continue;
    }
    uses_ += 1;
    alarms_[i] = Alarm{true, when, period, static_cast<AlarmId>(uses_ * kMax + i), fn};
    return alarms_[i].id;
  }
  return link::Status::WouldBlock;
}

link::Status AlarmTable::cancel(AlarmId id) {
  Alarm& a = alarms_[id % kMax];
  if (id == 0 || !a.used || a.id != id) {
    return link::Status::NotFound;
  }
  a.used = false;
  return link::Status();
}

void AlarmTable::run(std::uint64_t now) {
  for (Alarm& a : alarms_) {
    if (!a.used || a.when > now) {
      continue;
    }
    const Hook<std::uint64_t> fn =
        a.fn;  // the handler may cancel this alarm or set another into this slot
    if (a.period != 0) {
      a.when += a.period * (1 + (now - a.when) / a.period);
    } else {
      a.used = false;
    }
    fn(now);
  }
}

std::uint64_t AlarmTable::next() const {
  std::uint64_t next = UINT64_MAX;
  for (const Alarm& a : alarms_) {
    next = a.used && a.when < next ? a.when : next;
  }
  return next;
}

std::size_t AlarmTable::count() const {
  std::size_t n = 0;
  for (const Alarm& a : alarms_) {
    n += a.used ? 1 : 0;
  }
  return n;
}

}  // namespace tpp::fw
