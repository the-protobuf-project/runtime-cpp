// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/kept.cpp kept.cpp: when a kept value is written to the
 * flash. @ingroup fw_settings */
#include "tpp/firmware/settings/kept.hpp"

#include <algorithm>

namespace tpp::fw {

bool KeptBytes::read() {
  std::array<std::byte, Store::kMaxValue> found{};
  const Loaded got = store_.load(key_, found);
  there_ = got.ok() && got.size == bytes_.size();
  if (there_) {
    std::copy_n(found.begin(), bytes_.size(), bytes_.begin());
  }
  return there_;
}

void KeptBytes::take(Runner& runner, std::span<const std::byte> value) {
  if (there_ && std::equal(value.begin(), value.end(), bytes_.begin(), bytes_.end())) {
    return;
  }
  std::copy(value.begin(), value.end(), bytes_.begin());
  there_ = true;
  later(runner);
}

void KeptBytes::forget(Runner& runner) {
  if (!there_) {
    return;
  }
  there_ = false;
  later(runner);
}

void KeptBytes::drop(Runner& runner) {
  if (alarm_ != 0) {
    (void)runner.cancel(alarm_);
  }
  alarm_ = 0;
  there_ = waiting_ = false;
}

void KeptBytes::later(Runner& runner) {
  waiting_ = true;
  if (alarm_ != 0) {
    (void)runner.cancel(alarm_);
  }
  const auto set = runner.once(std::max(runner.now() + kStillMs, free_at_),
                               [this, &runner](std::uint64_t) { write(runner); });
  alarm_ = set.ok() ? set.value() : 0;
  if (!set.ok() && runner.now() >= free_at_) {
    write(runner);  // no alarm free: now, but never more often than the rule
  }
}

void KeptBytes::write(Runner& runner) {
  alarm_ = 0;
  free_at_ = runner.now() + kApartMs;
  waiting_ = !(there_ ? store_.save(key_, bytes_) : store_.erase(key_)).ok();
  if (!waiting_) {
    return;
  }
  const auto set =
      runner.once(free_at_, [this, &runner](std::uint64_t) { write(runner); });
  if (set.ok()) {
    alarm_ = set.value();
  }
}

}  // namespace tpp::fw
