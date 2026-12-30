// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/holds.cpp holds.cpp: the hold times of the outputs.
 * @ingroup fw_core */
#include "tpp/firmware/core/holds.hpp"

#include <algorithm>

namespace tpp::fw {

std::uint64_t Holds::serve(std::span<Part* const> parts, std::uint64_t now) {
  std::uint64_t next = UINT64_MAX;
  for (std::size_t i = 0; i < parts.size() && i < kMax; ++i) {
    Part& part = *parts[i];
    Hold& hold = holds_[i];
    const std::uint32_t most = part.max_hold_ms();
    if (most == 0) {
      continue;
    }
    const std::uint32_t writes = part.writes();
    if (part.at_safe()) {
      hold.until = UINT64_MAX;
    } else if (writes != hold.writes || hold.until == UINT64_MAX) {
      hold.until = now + most;
    } else if (now >= hold.until) {
      (void)part.end_hold();
      hold.until = part.at_safe() ? UINT64_MAX : now + kHoldRetryMs;
    }
    hold.writes = writes;
    next = std::min(next, hold.until);
  }
  return next;
}

}  // namespace tpp::fw
