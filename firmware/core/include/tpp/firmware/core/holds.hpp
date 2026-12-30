// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/holds.hpp holds.hpp: the hold times of
 * the outputs (max_hold_ms of firmware.yaml). An output that the application moved away
 * from its safe level goes back to it when no new write came for that long, with a link
 * or without one and in every life state. The runner owns the table: it uses no alarm, so
 * a full alarm table changes nothing. @ingroup fw_core */
#ifndef TPP_FIRMWARE_HOLDS_HPP_
#define TPP_FIRMWARE_HOLDS_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/parts/parts.hpp"

namespace tpp::fw {

/// When the chip refused the safe level at the end of a hold time, the next try comes
/// after this long, for as long as it refuses.
inline constexpr std::uint32_t kHoldRetryMs = 1000;

/// The end of the hold time of each part. No heap, no clock.
class Holds {
 public:
  static constexpr std::size_t kMax = 8;  ///< Parts that it can watch: Runner::kMaxParts.
  /// Looks at every part at time now: a new write starts the hold time of its part again,
  /// and a part whose time is over goes to its safe level. The parts are always the same
  /// ones in the same order. Returns when to look again (UINT64_MAX: only after a write).
  /// The runner calls it before the alarms and again after the link was pumped.
  /// @param parts the parts @param now the time now, in ms @return when to look again
  std::uint64_t serve(std::span<Part* const> parts, std::uint64_t now);

 private:
  /// What it knows of one part.
  struct Hold {
    /// The end of the hold time; UINT64_MAX: the part is at its safe level.
    std::uint64_t until = UINT64_MAX;
    std::uint32_t writes = 0;  ///< The writes of the application that were seen.
  };
  Hold holds_[kMax];  ///< One for each part.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_HOLDS_HPP_
