// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/runner_types.hpp runner_types.hpp: the
 * two small types that the runner (runner.hpp) is made with: its times and a watched
 * button. @ingroup fw_core */
#ifndef TPP_FIRMWARE_RUNNER_TYPES_HPP_
#define TPP_FIRMWARE_RUNNER_TYPES_HPP_

#include <cstdint>

#include "tpp/firmware/core/alarms.hpp"
#include "tpp/firmware/common/hook.hpp"
#include "tpp/firmware/parts/parts.hpp"
#include "tpp/firmware/health/retained.hpp"

namespace tpp::fw {

/// The times of the runner, in milliseconds. The defaults are the first values of the
/// design, [assumed] until a board has run them.
struct RunnerOptions {
  /// After the link has been lost this long, outputs that need the link go to their safe
  /// level.
  std::uint32_t safe_after_ms = 5000;
  /// The watchdog time of one pass; the watchdog is armed for the pass and stopped before
  /// the wait.
  std::uint32_t watchdog_ms = 8000;
  /// Longest wait on Link's own wait when records may be posted (Link's wait cannot be
  /// woken by a post). Development only.
  std::uint32_t latency_ms = 50;
  /// Running this long without a crash clears the crash count.
  std::uint32_t healthy_ms = kHealthyMs;
  /// In Safe, after this long the device restarts once, with one more try allowed.
  std::uint32_t safe_retry_ms = 3600000;
};

/// The hold of the claim button counts only while rounds keep coming: a longer time than
/// this between two of them starts the hold again, because nobody saw the button.
inline constexpr std::uint32_t kHoldGapMs = 1000;

/// One watched button of the runner: the part, what is told to, and the alarm that ends
/// its settling time.
struct ButtonWatch {
  Button* button = nullptr;  ///< The part.
  Hook<bool> hook;           ///< Called with the debounced state when it changes.
  AlarmId alarm = 0;         ///< The alarm of the settling time that runs now, or 0.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RUNNER_TYPES_HPP_
