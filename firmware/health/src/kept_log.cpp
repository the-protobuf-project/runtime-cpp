// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/src/kept_log.cpp kept_log.cpp: the Error and Warn lines in the
 * retained block, read at boot and written as they come. @ingroup fw_health */
#include "tpp/firmware/health/kept_log.hpp"

#include <cstring>

namespace tpp::fw {
namespace {
/// The text of the line that boot() adds after the lines of a start that ended.
constexpr char kRestart[] = "restart, reason";
/// Where the kept lines are in the retained memory of the chip, and how many fit; null
/// and 0 when not one fits. @param slots receives how many fit @return the place, or null
unsigned char* Place(std::uint32_t& slots) {
  void* block = nullptr;
  std::uint32_t size = 0;
  slots = 0;
  if (tpp_hw_retained(&block, &size) != TPP_LINK_OK || block == nullptr ||
      size < kKeptOffset + sizeof(RetainedLine)) {
    return nullptr;
  }
  slots = (size - kKeptOffset) / static_cast<std::uint32_t>(sizeof(RetainedLine));
  if (slots > KeptLog::kLines) {
    slots = KeptLog::kLines;
  }
  return static_cast<unsigned char*>(block) + kKeptOffset;
}
/// True when a line read from the block is one this library wrote and no restart cut
/// short. @param line the line @return true when it is good
bool Good(const RetainedLine& line) {
  return line.number != 0 && line.check == KeptCheck(line) &&
         line.level >= static_cast<std::uint8_t>(LogLevel::Error) &&
         line.level <= static_cast<std::uint8_t>(LogLevel::Warn);
}
}  // namespace

std::uint32_t KeptCheck(const RetainedLine& line) {
  RetainedLine c;
  std::memcpy(&c, &line, sizeof c);
  c.check = 0;
  std::uint32_t h = 2166136261u ^ kKeptMagic;
  const auto* p = reinterpret_cast<const unsigned char*>(&c);
  for (std::size_t i = sizeof c.check; i < sizeof c; ++i) {
    h = (h ^ p[i]) * 16777619u;
  }
  return h;
}

void KeptLog::boot(const BootInfo& info) {
  found_ = 0;
  next_ = 1;
  unsigned char* where = Place(slots_);
  if (where == nullptr) {
    return;
  }
  if (info.reason != TPP_HW_RESET_POWER_ON) {
    for (std::uint32_t s = 0; s < slots_;
         ++s) {  // the good lines, sorted by their number as they come in
      RetainedLine l;
      std::memcpy(&l, where + s * sizeof l, sizeof l);
      if (!Good(l)) {
        continue;
      }
      std::uint32_t at = found_++;
      for (; at > 0 && found_lines_[at - 1].number > l.number; --at) {
        found_lines_[at] = found_lines_[at - 1];
      }
      found_lines_[at] = l;
    }
  }
  // Written again from slot 0 and from the number 1, so the numbers never run out and a
  // block of another size reads the same.
  std::memset(where, 0, slots_ * sizeof(RetainedLine));
  for (std::uint32_t i = 0; i < found_; ++i) {
    std::memcpy(texts_[i], found_lines_[i].text, sizeof found_lines_[i].text);
    texts_[i][kTextSize - 1] = '\0';
    put(line(i));
  }
  if (found_ == 0 || std::strcmp(texts_[found_ - 1], kRestart) == 0) {
    return;
  }
  const LogEntry restart{0, kRestart, static_cast<std::int32_t>(info.reason), true,
                         LogLevel::Warn};
  put(restart);
  if (found_ ==
      slots_) {  // it took the place of the oldest line in the block: so too in the copy
    for (std::uint32_t i = 1; i < found_; ++i) {
      found_lines_[i - 1] = found_lines_[i];
      std::memcpy(texts_[i - 1], texts_[i], kTextSize);
    }
    --found_;
  }
  RetainedLine& l = found_lines_[found_];
  l = RetainedLine{};
  l.value = restart.value;
  l.level = static_cast<std::uint8_t>(LogLevel::Warn);
  l.has_value = 1;
  std::memcpy(texts_[found_++], kRestart, sizeof kRestart);
}

LogEntry KeptLog::line(std::uint32_t i) const {
  if (i >= found_) {
    return LogEntry{};
  }
  const RetainedLine& l = found_lines_[i];
  return LogEntry{0, texts_[i], l.value, l.has_value != 0,
                  static_cast<LogLevel>(l.level)};
}

void KeptLog::keep(const LogEntry& entry) {
  if (entry.level == LogLevel::Error || entry.level == LogLevel::Warn) {
    put(entry);
  }
}

void KeptLog::put(const LogEntry& entry) {
  std::uint32_t slots = 0;
  unsigned char* where = slots_ == 0 ? nullptr : Place(slots);
  if (where == nullptr || slots != slots_) {
    return;
  }
  RetainedLine l;
  l.number = next_;
  l.value = entry.value;
  l.level = static_cast<std::uint8_t>(entry.level);
  l.has_value = entry.has_value ? 1 : 0;
  for (std::size_t i = 0; i < sizeof l.text && entry.text[i] != '\0'; ++i) {
    l.text[i] = entry.text[i];
  }
  l.check = KeptCheck(l);
  std::memcpy(where + ((next_ - 1) % slots_) * sizeof l, &l, sizeof l);
  next_ = next_ == UINT32_MAX ? 1 : next_ + 1;
}

}  // namespace tpp::fw
