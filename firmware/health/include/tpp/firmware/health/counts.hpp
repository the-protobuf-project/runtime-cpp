// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/include/tpp/firmware/health/counts.hpp counts.hpp: the fault
 * counters that survive a restart: why the chip started, how many times each, and how
 * often the link was lost. They sit in the retained block, after the block of the crash
 * loop rule, with a check value of their own, so damage to one does not spoil the other.
 * @ingroup fw_health */
#ifndef TPP_FIRMWARE_COUNTS_HPP_
#define TPP_FIRMWARE_COUNTS_HPP_

#include <cstdint>
#include <type_traits>

#include "tpp/firmware/health/retained.hpp"
#include "tpp/hw.h"

namespace tpp::fw {

/// The counters as the retained block holds them. A counter stops at 65535.
struct RetainedCounts {
  std::uint32_t magic = 0;        ///< kCountsMagic when this library wrote it.
  std::uint32_t check = 0;        ///< The check value of every other byte.
  std::uint16_t restarts[8]{};    ///< Starts for each tpp_hw_reset, by its number.
  std::uint16_t link_losses = 0;  ///< Sessions that were lost.
  std::uint16_t spare = 0;        ///< 0.
};
static_assert(std::has_unique_object_representations_v<RetainedCounts> &&
                  sizeof(RetainedCounts) == 28,
              "plain bytes, no padding; a change needs a new magic");

/// "TPC" and the layout number 1.
inline constexpr std::uint32_t kCountsMagic = 0x54504301u;
/// Where the counters start in the retained block.
inline constexpr std::uint32_t kCountsOffset = sizeof(RetainedBlock);

/// The counters of the device since its last power on. On a chip with no retained block
/// they start at zero at every Boot.
class CountBook {
 public:
  /// Counts this start. A power on, a reset pin or a damaged block starts from zero.
  /// @param info what Boot learned
  void boot(const BootInfo& info);
  /// Counts a lost session.
  void link_lost();
  /// How many times the chip started for this reason. @param reason the reset reason
  /// @return how many times the chip started for this reason
  std::uint16_t restarts(tpp_hw_reset reason) const {
    return counts_.restarts[static_cast<unsigned>(reason) & 7u];
  }
  /// How many sessions were lost. @return how many sessions were lost
  std::uint16_t link_losses() const {
    return counts_.link_losses;
  }

 private:
  /// Writes the counters into the retained block, if the chip has one with room.
  void store();
  RetainedCounts counts_;  ///< The counters now.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_COUNTS_HPP_
