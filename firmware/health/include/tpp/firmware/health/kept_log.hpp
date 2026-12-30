// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/include/tpp/firmware/health/kept_log.hpp kept_log.hpp: the last
 * Error and Warn lines of the log, kept in the retained block, so that a watchdog reset
 * or a crash does not take them. Each line is a copy of its text, not a pointer (a new
 * firmware puts its strings elsewhere), with a check value of its own: a restart in the
 * middle of a write spoils that line and no other. Writing a line is a copy of a few
 * bytes and a check value over 32 of them, and it never blocks. No heap.
 * @ingroup fw_health */
#ifndef TPP_FIRMWARE_KEPT_LOG_HPP_
#define TPP_FIRMWARE_KEPT_LOG_HPP_

#include <cstdint>
#include <type_traits>

#include "tpp/firmware/health/log_ring.hpp"
#include "tpp/firmware/health/retained.hpp"

namespace tpp::fw {

/// One kept line, as the retained block holds it.
struct RetainedLine {
  /// The check value of every other byte, mixed with kKeptMagic.
  std::uint32_t check = 0;
  /// The number of the line in the kept log, from 1; 0 is a slot that holds nothing.
  std::uint32_t number = 0;
  std::int32_t value = 0;      ///< The number that is written after the text.
  std::uint8_t level = 0;      ///< The LogLevel.
  std::uint8_t has_value = 0;  ///< 1 for a line with a number.
  /// The text, cut to 18 bytes; without an end mark when it fills them.
  char text[18]{};
};
static_assert(std::has_unique_object_representations_v<RetainedLine> &&
                  sizeof(RetainedLine) == 32,
              "plain bytes, no padding; a change needs a new magic");

/// "TPK" and the layout number 1, mixed into the check value of each line.
inline constexpr std::uint32_t kKeptMagic = 0x54504B01u;
/// Where the kept lines start in the retained block: behind the note of the write budget
/// (write_budget.hpp says so too).
inline constexpr std::uint32_t kKeptOffset = 72;

/// The kept lines. It reads the block once, at boot(), and from then on keeps each Error
/// or Warn line that the ring takes.
class KeptLog {
 public:
  /// The most lines kept; a chip with a smaller block keeps as many as fit, none below
  /// 104 bytes.
  static constexpr std::uint32_t kLines = 6;
  /// The text of a line as read, with its end mark.
  static constexpr std::uint32_t kTextSize = 19;

  /// Reads the lines that the last starts left. A power on, or a block too small for one
  /// line, starts empty. When the newest line found is not already a restart line, it
  /// adds one, "restart, reason" and the reason of this start, to the block and to what
  /// found() counts, so that the reader sees why the lines before it end. @param info
  /// what Boot learned
  void boot(const BootInfo& info);
  /// Keeps a copy of a line, if it is an Error or a Warn and the block has room. Lines of
  /// other levels are ignored. @param entry the line
  void keep(const LogEntry& entry);
  /// How many lines boot() found, its restart line included; keep() does not change it.
  /// @return how many lines boot() found
  std::uint32_t found() const {
    return found_;
  }
  /// The i-th line that boot() found, oldest first, with its text in this object: it
  /// lives as long as the KeptLog. @param i from 0 to found() - 1 @return the line, or an
  /// empty one past the end
  LogEntry line(std::uint32_t i) const;
  /// How many slots the block has for lines (0 to kLines). @return how many slots the
  /// block has
  std::uint32_t slots() const {
    return slots_;
  }

 private:
  /// Writes a line into its slot, with its number and check value. @param entry the line
  void put(const LogEntry& entry);
  RetainedLine found_lines_[kLines];  ///< The lines that boot() found, oldest first.
  char texts_[kLines][kTextSize]{};   ///< Their texts, with an end mark.
  std::uint32_t found_ = 0;           ///< How many it found.
  /// Slots in the block; 0 before boot() or without room.
  std::uint32_t slots_ = 0;
  std::uint32_t next_ = 1;  ///< The number of the next line.
};

/// The check value of a kept line: FNV-1a over every byte but the check, from kKeptMagic.
/// @param line the line @return its check value
std::uint32_t KeptCheck(const RetainedLine& line);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_KEPT_LOG_HPP_
