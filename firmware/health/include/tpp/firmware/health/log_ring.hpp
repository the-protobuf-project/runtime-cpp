// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/include/tpp/firmware/health/log_ring.hpp log_ring.hpp: the last
 * lines of the device's log, in RAM. A line is a constant text and, when it helps, one
 * number; the text is put together only when a line is read, so writing a line is a few
 * stores and never blocks. No heap, no clock. A restart empties it; a KeptLog given to
 * keep_in() keeps its Error and Warn lines through one. @ingroup fw_health */
#ifndef TPP_FIRMWARE_LOG_RING_HPP_
#define TPP_FIRMWARE_LOG_RING_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace tpp::fw {

/// The kept lines of the log (kept_log.hpp), which the ring feeds.
class KeptLog;

/// How important a line is, and how much is kept. The numbers are those of
/// tpp.firmware.v1.LogLevel.
enum class LogLevel : std::uint8_t {
  Off = 1,    ///< Nothing is kept.
  Error = 2,  ///< Only errors.
  Warn = 3,   ///< Errors and warnings.
  Info = 4,   ///< Errors, warnings and notes.
  Debug = 5,  ///< Everything.
};

/// One line of the log.
struct LogEntry {
  /// The number of the line, from 1; after 2147483647 comes 1.
  std::uint32_t sequence = 0;
  const char* text = "";            ///< The text, a constant of the program.
  std::int32_t value = 0;           ///< The number that is written after the text.
  bool has_value = false;           ///< False for a line with no number.
  LogLevel level = LogLevel::Info;  ///< How important it is.
};

/// The ring. Only the runner's task uses it.
class LogRing {
 public:
  /// Lines that are kept; a new one takes the place of the oldest.
  static constexpr std::uint32_t kLines = 24;
  /// The largest number of a line.
  static constexpr std::uint32_t kLastSequence = 2147483647;

  /// Keeps a line. text must live as long as the program (a string in the code), in
  /// ASCII. A line less important than the level is dropped and gets no number.
  /// @param level the level of the line @param text the line, a string that lives as long
  /// as the program
  void add(LogLevel level, const char* text) {
    put(LogEntry{0, text, 0, false, level});
  }
  /// The same with a number after the text ("pin refused" and 19 reads "pin refused 19").
  /// @param level the level of the line @param text the line, a string that lives as long
  /// as the program @param value the number
  void add(LogLevel level, const char* text, std::int32_t value) {
    put(LogEntry{0, text, value, true, level});
  }
  /// Gives each line that the ring takes from now on to kept too, which copies the Error
  /// and Warn lines into the retained block. @param kept the kept log, or null for none;
  /// it must outlive the ring
  void keep_in(KeptLog* kept) {
    kept_ = kept;
  }
  /// Says how much is kept from now on. @param level the least level kept
  void set_level(LogLevel level) {
    level_ = level;
  }
  /// How much is kept. @return how much is kept
  LogLevel level() const {
    return level_;
  }
  /// How many lines the ring holds. @return how many lines the ring holds
  std::uint32_t size() const {
    return count_;
  }
  /// The first line that is newer than the line with this number, or null when there is
  /// none. 0, a number that was overwritten and a number from before a restart give the
  /// oldest line. @param sequence the number of a line @return the first newer line, or
  /// null
  const LogEntry* after(std::uint32_t sequence) const;
  /// Writes the line as text into out, cut to what fits, with an end mark. Returns its
  /// length. @param entry the line @param out receives the text @return the length of the
  /// text
  static std::size_t Print(const LogEntry& entry, std::span<char> out);

 private:
  /// Keeps an entry, with the next number. @param entry the entry
  void put(const LogEntry& entry);
  LogEntry lines_[kLines];   ///< The lines.
  std::uint32_t head_ = 0;   ///< Where the next line goes.
  std::uint32_t count_ = 0;  ///< Lines held.
  /// The number of the newest line; 0 before the first.
  std::uint32_t last_ = 0;
  LogLevel level_ = LogLevel::Info;  ///< How much is kept.
  KeptLog* kept_ = nullptr;          ///< Where Error and Warn lines are copied, or null.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_LOG_RING_HPP_
