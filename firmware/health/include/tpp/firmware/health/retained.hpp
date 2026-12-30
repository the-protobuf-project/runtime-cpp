// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/include/tpp/firmware/health/retained.hpp retained.hpp: the part
 * of the retained block that the crash loop rule keeps: how many crash restarts in a row,
 * with a check value. A plain struct, no heap, no pointers. The hw implementation puts
 * the block in memory that survives a restart (tpp_hw_retained); a block that fails its
 * check is a clean start. @ingroup fw_health */
#ifndef TPP_FIRMWARE_RETAINED_HPP_
#define TPP_FIRMWARE_RETAINED_HPP_

#include <cstdint>
#include <type_traits>

#include "tpp/firmware/health/life.hpp"
#include "tpp/hw.h"

namespace tpp::fw {

/// The first bytes of the retained block of the chip. All fields are fixed size and there
/// is no padding, so the check value covers every byte.
struct RetainedBlock {
  /// kRetainedMagic when the block was written by this library; anything else is a block
  /// that was never written or was damaged.
  std::uint32_t magic = 0;
  std::uint32_t check = 0;  ///< The check value of every other byte (RetainedCheck).
  /// Boots since the last power on, a reset pin or a clean start.
  std::uint32_t boots = 0;
  /// Crash restarts in a row (a watchdog, a panic or a brown-out), cleared after
  /// kHealthyMs of running.
  std::uint16_t crashes = 0;
  std::uint8_t last_reason = 0;  ///< The tpp_hw_reset of the last Boot.
  /// The life state at the last move (a Life), so that a crash leaves where it was.
  std::uint8_t last_life = 0;
};
static_assert(std::is_trivially_copyable_v<RetainedBlock> &&
                  std::has_unique_object_representations_v<RetainedBlock>,
              "plain bytes, no padding");
static_assert(sizeof(RetainedBlock) == 16,
              "the layout of the block is part of its magic: change both");

/// "TPR" and the layout number 1. A change of the struct changes it, so an old block is a
/// clean start.
inline constexpr std::uint32_t kRetainedMagic = 0x54505201u;
/// Crash restarts in a row that end in Safe (3 crashes, each within kHealthyMs of the
/// Boot before it).
inline constexpr std::uint16_t kCrashLimit = 3;
/// How long the device must run without a crash before the count is cleared: ten minutes.
inline constexpr std::uint32_t kHealthyMs = 10u * 60u * 1000u;

/// The check value of a block: FNV-1a over every byte, with the check field counted as
/// zero. @param block the block @return the FNV-1a check value
std::uint32_t RetainedCheck(const RetainedBlock& block);
/// True when the magic is right and the check value agrees with the bytes. @param block
/// the block @return true when the magic is right and the check value agrees with the
/// bytes
bool RetainedValid(const RetainedBlock& block);

/// What Boot learned from the reset reason and the block.
struct BootInfo {
  tpp_hw_reset reason = TPP_HW_RESET_UNKNOWN;  ///< Why the chip started, as the hw said.
  /// Crash restarts in a row, this one included.
  std::uint16_t crashes = 0;
  std::uint32_t boots = 0;  ///< Boots since the last clean start.
  /// True when the block was not trusted (power on, reset pin, damaged, never written) or
  /// the chip has none.
  bool fresh = true;
  /// True when crashes reached kCrashLimit: the next state is Safe.
  bool loop = false;
};

/// The crash loop rule over the retained block of the chip. It holds no copy: every call
/// reads the block, changes it and writes it back with a new check value.
class CrashLoop {
 public:
  /// Applies the reset reason at Boot. A power on or a reset pin starts clean; a block
  /// that is not valid starts clean; a watchdog, a crash or a brown-out adds one crash;
  /// any other reason keeps the count. Without a retained block (the chip has none) it
  /// answers a fresh start with no crashes. @param reason the reset reason @return what
  /// Boot learned: the reset reason and the crash count
  BootInfo boot(tpp_hw_reset reason);
  /// The device ran kHealthyMs: the crash count is cleared (written only when it was not
  /// zero).
  void healthy();
  /// Leaves room for one try after Safe: the count becomes kCrashLimit - 1, so a crash on
  /// the way ends in Safe again.
  void allow_one_more();
  /// Notes the life state in the block, for the post-mortem. @param state the life state
  void note(Life state);

 private:
  /// Reads the block of the chip into out; false when the chip has none or the block is
  /// not valid (out is then a clean block). @param out receives the block @return true
  /// when it is valid
  bool load(RetainedBlock& out) const;
  /// Writes the block with its magic and a new check value; false when the chip has none.
  /// @param block the block; its magic and check value are set @return true when it was
  /// written
  bool store(RetainedBlock& block) const;
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RETAINED_HPP_
