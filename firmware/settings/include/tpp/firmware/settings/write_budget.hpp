// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/write_budget.hpp
 * write_budget.hpp: how often settings may be written to the flash. A flash wears out
 * with each write, and a host could write for ever. So there is an allowance: some writes
 * at once, for a person who sets up a new device, and then one more a minute. What is
 * left, and how much of the minute has passed, is noted in the retained block: a restart
 * gives nothing back and takes nothing away. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_WRITE_BUDGET_HPP_
#define TPP_FIRMWARE_WRITE_BUDGET_HPP_

#include <cstdint>
#include <type_traits>

#include "tpp/firmware/health/kept_log.hpp"
#include "tpp/firmware/pins/pin_memory.hpp"

namespace tpp::fw {

/// The most writes that can be saved up.
inline constexpr std::uint32_t kWritesAtOnce = 16;
/// The time after which one more write is allowed.
inline constexpr std::uint32_t kWriteEveryMs = 60'000;
/// How often the time is noted while writes are missing: a restart without notice loses
/// at most this much of it.
inline constexpr std::uint32_t kNoteEveryMs = 10'000;

/// The note as the retained block holds it.
struct RetainedWrites {
  /// The writes that are left, 0 to kWritesAtOnce, and from bit 8 on the milliseconds
  /// that have passed of the next one's wait.
  std::uint32_t left = 0;
  std::uint32_t check = 0;  ///< The check value of the word before it.
};
static_assert(std::has_unique_object_representations_v<RetainedWrites> &&
                  sizeof(RetainedWrites) == 8,
              "plain bytes, no padding");

/// Where the note starts in the retained block: behind the 64 bytes that every chip with
/// such a block has.
inline constexpr std::uint32_t kWritesOffset = kPinsOffset + sizeof(RetainedPins);
static_assert(kWritesOffset + sizeof(RetainedWrites) == kKeptOffset,
              "the kept lines of the log come right behind the note");

/// The allowance of flash writes. A device starts with all of it after its power came on.
/// After a restart it goes on with what was left and with the part of the minute that had
/// passed, so the running time of a device that restarts or wakes often adds up. The time
/// in which it was off or asleep does not count. A chip whose retained block has no room
/// for the note (fewer than 72 bytes, or none) cannot know that: there a start starts
/// with no writes, and gets one a minute, unless the power came on or the reset pin was
/// pulled, which no host can do.
class WriteBudget {
 public:
  /// The time now, in milliseconds since the start: gives back a write for each
  /// kWriteEveryMs that has passed, and notes the rest. Without this call the allowance
  /// only shrinks. @param now the time now, in ms
  void clock(std::uint64_t now);
  /// Takes count writes, before they are done. False when fewer are left: then none is
  /// taken. @param count the writes to take @return false when fewer are left
  bool take(std::uint32_t count);
  /// Gives back one write that was taken and did not reach the flash.
  void give_back();
  /// When clock() wants to be called again to note the time; UINT64_MAX when no write is
  /// missing. @return when clock() wants to be called again
  std::uint64_t due() const {
    return !read_ || left_ >= kWritesAtOnce ? UINT64_MAX : now_ + kNoteEveryMs;
  }

 private:
  /// Reads the note, once.
  void load();
  /// Writes the note, if the chip has room for it.
  void store() const;
  std::uint64_t now_ = 0;  ///< The last time that is known.
  /// How much of the wait for the next write has passed, below kWriteEveryMs.
  std::uint32_t part_ = 0;
  std::uint32_t left_ = 0;  ///< The writes that are left.
  bool read_ = false;       ///< The note was read.
  bool timed_ = false;      ///< The time is known.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_WRITE_BUDGET_HPP_
